/* Drive mode's Bluetooth. See nav_ble.h.
 *
 * The service is the Nordic UART one, which Buddy Nav looks for: the phone writes
 * to RX. TX belongs to the service, and nothing is ever sent on it. There is no pairing in
 * this protocol, so anyone in range can connect and send directions while no other phone is
 * connected. All they reach is the screen and the phrases spoken from it: a conversation
 * (CONFIG_BUDDY_NAV_TALK) goes over Wi-Fi and takes nothing from here.
 */
#include "nav_ble.h"
#include "sdkconfig.h"
#if CONFIG_BUDDY_NAV
#include "nav.h"
#include "nav_ui.h"
#include "nav_voice.h"
#include "board_pins.h"
#include "mem_report.h"
#include "prov.h"
#if CONFIG_BUDDY_NAV_TALK
#include "net.h"
#include "status.h"
#endif

#include <stdio.h>
#include <string.h>
#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

static const char *TAG = "nav";

#define TICK_MS       100
#define HOLD_MS       3000               /* BTN2, to go in or out while running */

/* 6e40000X-b5a3-f393-e0a9-e50e24dcca9e, little-endian as NimBLE wants it. */
#define NUS_UUID(x) BLE_UUID128_INIT(0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0, \
                                     0x93, 0xf3, 0xa3, 0xb5, x, 0x00, 0x40, 0x6e)
static const ble_uuid128_t SVC_UUID = NUS_UUID(0x01);
static const ble_uuid128_t RX_UUID  = NUS_UUID(0x02);
static const ble_uuid128_t TX_UUID  = NUS_UUID(0x03);

typedef enum { EV_WRITE, EV_UP, EV_DOWN } ev_kind_t;
typedef struct {
    ev_kind_t kind;
    uint16_t len;
    uint8_t *data;                       /* EV_WRITE's, to be freed by whoever takes it */
} ev_t;

static QueueHandle_t s_events;
static nav_t *s_nav;
#if CONFIG_BUDDY_NAV_SPEAK
static nav_say_t s_say;
#endif
static volatile uint16_t s_conn = BLE_HS_CONN_HANDLE_NONE;
#if CONFIG_BUDDY_NAV_TALK
static bool s_calm;                      /* asked for on this connection; NimBLE's task only */
#endif

/* Which kind of boot the last one asked for. RTC memory keeps it through esp_restart()
 * and holds noise after a power cut, hence two unlikely words and the reset reason. */
#define ASK_DRIVE 0x4e415631u
#define ASK_BUDDY 0x42554459u
static RTC_NOINIT_ATTR uint32_t s_ask;
static bool s_driving;

bool nav_ble_wanted(void)
{
    gpio_config_t in = { .pin_bit_mask = 1ULL << PIN_BTN2, .mode = GPIO_MODE_INPUT,
                         .pull_up_en = GPIO_PULLUP_ENABLE };
    gpio_config(&in);
    const uint32_t ask = esp_reset_reason() == ESP_RST_SW ? s_ask : 0;
    s_ask = 0;
    if (ask == ASK_DRIVE || ask == ASK_BUDDY) {
        /* The thumb that asked is still on the button: do not read it again. */
        s_driving = ask == ASK_DRIVE;
        ESP_LOGI(TAG, "BTN2 was held: %s", s_driving ? "drive mode" : "back to the Buddy");
        return s_driving;
    }
    /* Low for 100 ms on end: the button's 100 nF charges through 10 k in a few ms, and
     * that must not pass for a thumb. */
    for (int i = 0; i < 10; i++) {
        vTaskDelay(pdMS_TO_TICKS(10));
        if (gpio_get_level(PIN_BTN2) != 0) return false;
    }
    ESP_LOGI(TAG, "BTN2 held at power-on: drive mode");
    s_driving = true;
    return true;
}

bool nav_ble_driving(void) { return s_driving; }

/* It restarts while the button is still down, so the change of screen is what tells the
 * thumb to let go. It also means voice.c, which acts on the release, never sees one and
 * opens no conversation. */
void nav_ble_poll_button(void)
{
    static bool seen_up;                 /* a hold that began before this boot is not one */
    static int64_t down_at;
    static bool told;
    const int64_t now = esp_timer_get_time() / 1000;
    if (gpio_get_level(PIN_BTN2) != 0) {
        seen_up = true;
        down_at = 0;
        told = false;
        return;
    }
    if (!seen_up) return;
    if (!down_at) down_at = now;
    if (!told && now - down_at >= 500) {
        told = true;
        ESP_LOGI(TAG, "BTN2 down: hold it %d s to %s", HOLD_MS / 1000,
                 s_driving ? "leave drive mode" : "enter drive mode");
    }
    if (now - down_at < HOLD_MS) return;
    s_ask = s_driving ? ASK_BUDDY : ASK_DRIVE;
    ESP_LOGW(TAG, "BTN2 held: restarting into %s", s_driving ? "the Buddy" : "drive mode");
    vTaskDelay(pdMS_TO_TICKS(100));      /* let the line leave the UART */
    esp_restart();
}

/* ---- NimBLE's task: copy and leave ------------------------------------------ */

static void post(ev_kind_t kind)
{
    const ev_t e = { .kind = kind };
    /* Waits, unlike a write: a lost "disconnected" would leave an old arrow up. */
    xQueueSend(s_events, &e, pdMS_TO_TICKS(500));
}

#if CONFIG_BUDDY_NAV_TALK
/* Fewer turns at the radio for Bluetooth, so a conversation's Wi-Fi gets more, and longer
 * without one before the phone is taken for gone. Asked for once the app has written
 * something: finding the service first goes quicker at the phone's own pace. */
static void ask_for_calm(void)
{
    const struct ble_gap_upd_params p = {
        .itvl_min = BLE_GAP_CONN_ITVL_MS(90), .itvl_max = BLE_GAP_CONN_ITVL_MS(120),
        .latency = 0, .supervision_timeout = BLE_GAP_SUPERVISION_TIMEOUT_MS(10000),
    };
    int rc = ble_gap_update_params(s_conn, &p);
    if (rc) ESP_LOGW(TAG, "connection interval not asked for (rc=%d)", rc);
}
#endif

static int on_access(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn; (void)attr; (void)arg;
    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR) return BLE_ATT_ERR_UNLIKELY;
    uint16_t len = OS_MBUF_PKTLEN(ctxt->om);
    if (!len) return 0;
#if CONFIG_BUDDY_NAV_TALK
    if (!s_calm) { s_calm = true; ask_for_calm(); }
#endif
    ev_t e = { .kind = EV_WRITE, .data = heap_caps_malloc(len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) };
    if (!e.data) return BLE_ATT_ERR_INSUFFICIENT_RES;
    if (ble_hs_mbuf_to_flat(ctxt->om, e.data, len, &e.len) != 0 ||
        xQueueSend(s_events, &e, pdMS_TO_TICKS(50)) != pdTRUE)
        heap_caps_free(e.data);
    return 0;
}

static const struct ble_gatt_svc_def SVCS[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &SVC_UUID.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            { .uuid = &TX_UUID.u, .access_cb = on_access,
              .flags = BLE_GATT_CHR_F_NOTIFY },
            { .uuid = &RX_UUID.u, .access_cb = on_access,
              .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP },
            { 0 },
        },
    },
    { 0 },
};

static void advertise(void);

static int on_gap(struct ble_gap_event *ev, void *arg)
{
    (void)arg;
    switch (ev->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (ev->connect.status != 0) { advertise(); break; }
        s_conn = ev->connect.conn_handle;
#if CONFIG_BUDDY_NAV_TALK
        s_calm = false;
#endif
        ESP_LOGI(TAG, "phone connected");
        post(EV_UP);
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        s_conn = BLE_HS_CONN_HANDLE_NONE;
        ESP_LOGI(TAG, "phone gone (reason %d)", ev->disconnect.reason);
        post(EV_DOWN);
        advertise();
        break;
    case BLE_GAP_EVENT_CONN_UPDATE: {
        struct ble_gap_conn_desc d;
        if (ble_gap_conn_find(ev->conn_update.conn_handle, &d) == 0)
            ESP_LOGI(TAG, "connection interval %d ms, gone after %d ms (status %d)",
                     d.conn_itvl * 5 / 4, d.supervision_timeout * 10, ev->conn_update.status);
        break;
    }
    case BLE_GAP_EVENT_ADV_COMPLETE:
        advertise();
        break;
    default:
        break;
    }
    return 0;
}

static void advertise(void)
{
    /* The UUID in the advertisement and the name in the scan response: 31 bytes do not
     * hold both, and the UUID is what the app searches for. */
    struct ble_hs_adv_fields f = {
        .flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP,
        .uuids128 = &SVC_UUID, .num_uuids128 = 1, .uuids128_is_complete = 1,
    };
    const char *name = ble_svc_gap_device_name();
    struct ble_hs_adv_fields rsp = {
        .name = (const uint8_t *)name, .name_len = strlen(name), .name_is_complete = 1,
    };
    const struct ble_gap_adv_params p = {
        .conn_mode = BLE_GAP_CONN_MODE_UND, .disc_mode = BLE_GAP_DISC_MODE_GEN,
        .itvl_min = BLE_GAP_ADV_ITVL_MS(100), .itvl_max = BLE_GAP_ADV_ITVL_MS(100),
    };
    int rc = ble_gap_adv_set_fields(&f);
    if (!rc) rc = ble_gap_adv_rsp_set_fields(&rsp);
    if (!rc) rc = ble_gap_adv_start(BLE_OWN_ADDR_PUBLIC, NULL, BLE_HS_FOREVER, &p, on_gap, NULL);
    if (rc && rc != BLE_HS_EALREADY) ESP_LOGE(TAG, "not advertising (rc=%d)", rc);
    else ESP_LOGI(TAG, "advertising as '%s'", name);
}

static void on_sync(void)
{
    ble_hs_util_ensure_addr(0);
    advertise();
}

static void on_reset(int reason)
{
    ESP_LOGW(TAG, "host reset, reason %d", reason);
    s_conn = BLE_HS_CONN_HANDLE_NONE;
    post(EV_DOWN);
}

static void host_task(void *arg)
{
    (void)arg;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

/* ---- the LVGL task: everything else ------------------------------------------ */

/* What kind of write came in, to tell a phone that sends nothing from one that is not
 * understood. Kinds, flags and lengths only: the words are where somebody is driving. */
static void log_kind(const uint8_t *d, size_t len)
{
    if (len < 5 || (d[0] != 0xab && d[0] != 0xea)) return;      /* a later piece */
    if (d[4] == 0xef && len >= 8)
        ESP_LOGI(TAG, "got a route: state %02x icon %u trip %u, %u of %u bytes", d[5], d[6], d[7],
                 (unsigned)len, (unsigned)(d[1] << 8 | d[2]) + 3);
    else
        ESP_LOGI(TAG, "got %02x %02x, %u of %u bytes", d[3], d[4],
                 (unsigned)len, (unsigned)(d[1] << 8 | d[2]) + 3);
}

#if CONFIG_BUDDY_NAV_TALK
/* What the conversation is doing, as a ring round the glass: it covers none of the
 * directions, and is seen without looking at it. */
static void show_talk(void)
{
    static const uint32_t k_ring[] = {
        [STATUS_CONNECTING] = 0x9e9e9e, [STATUS_LISTENING] = 0x00e676,
        [STATUS_THINKING] = 0xffc107, [STATUS_SPEAKING] = 0x2196f3, [STATUS_ERROR] = 0xff1744,
    };
    const status_t s = status_get();
    nav_ui_talk(s != STATUS_NONE, s < sizeof(k_ring) / sizeof(k_ring[0]) ? k_ring[s] : 0);
}
#endif

static void on_tick(lv_timer_t *t)
{
    (void)t;
    const int64_t now = esp_timer_get_time() / 1000;
    const nav_phase_t was = s_nav->phase;
    ev_t e;
    while (xQueueReceive(s_events, &e, 0) == pdTRUE) {
        switch (e.kind) {
        case EV_WRITE:
            /* The words are never logged: where somebody is driving is nobody's log line. */
            log_kind(e.data, e.len);
            if (nav_feed(s_nav, e.data, e.len) == NAV_GOT_STRANGER && s_conn != BLE_HS_CONN_HANDLE_NONE) {
                /* There is one connection to have, and Buddy Nav cannot get in while another
                 * app sits on it. */
                ESP_LOGW(TAG, "not Buddy Nav: disconnecting it");
                ble_gap_terminate(s_conn, BLE_ERR_REM_USER_CONN_TERM);
            }
            heap_caps_free(e.data);
            break;
        case EV_UP:
            nav_link(s_nav, true, now);
            break;
        case EV_DOWN:
            nav_link(s_nav, false, now);
            break;
        }
    }
    nav_tick(s_nav, now);
    if (s_nav->phase != was) {
        static const char *const k_name[] = { "waiting", "route", "lost", "Waze",
                                              "Waze not on the screen" };
        ESP_LOGI(TAG, "%s -> %s", k_name[was], k_name[s_nav->phase]);
    }
#if CONFIG_BUDDY_NAV_TALK
    show_talk();
#endif
    nav_ui_draw(s_nav);
#if CONFIG_BUDDY_NAV_SPEAK
    nav_phrase_t p;
    if (nav_say_next(&s_say, s_nav, now, nav_voice_idle(), &p)) {
        ESP_LOGI(TAG, "saying %d clips", p.count);      /* not which: that is a direction */
        nav_voice_say(&p);
    }
#endif
}

static esp_err_t radio_start(void)
{
    esp_err_t err = nimble_port_init();
    if (err != ESP_OK) return err;
    ble_hs_cfg.sync_cb  = on_sync;
    ble_hs_cfg.reset_cb = on_reset;
    /* A whole packet in one write where the phone is willing. */
    ble_att_set_preferred_mtu(BLE_ATT_MTU_MAX);
    ble_svc_gap_init();
    ble_svc_gatt_init();
    if (ble_gatts_count_cfg(SVCS) || ble_gatts_add_svcs(SVCS)) return ESP_FAIL;
    ble_svc_gap_device_name_set(prov_serial());
    nimble_port_freertos_init(host_task);
    return ESP_OK;
}

void nav_ble_start(lv_obj_t *scr)
{
    s_events = xQueueCreate(16, sizeof(ev_t));
    s_nav = heap_caps_malloc(sizeof(*s_nav), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_events || !s_nav) { ESP_LOGE(TAG, "no memory for drive mode"); return; }
    nav_init(s_nav, (int64_t)CONFIG_BUDDY_NAV_LOST_S * 1000);
    nav_ui_create(scr);
    nav_ui_draw(s_nav);
    esp_err_t err = radio_start();
    if (err != ESP_OK) ESP_LOGE(TAG, "Bluetooth did not start: %s", esp_err_to_name(err));
#if CONFIG_BUDDY_NAV_SPEAK
    /* After the radio, which needs its memory in one piece. The screen does without. */
    nav_say_init(&s_say);
    if (!nav_voice_start()) ESP_LOGE(TAG, "drive mode will not speak");
#endif
    mem_report("drive mode");
#if CONFIG_BUDDY_NAV_TALK
    /* Last: the directions come first in memory too. */
    net_start_for_drive();
#endif
    lv_timer_create(on_tick, TICK_MS, NULL);
}

#endif /* CONFIG_BUDDY_NAV */
