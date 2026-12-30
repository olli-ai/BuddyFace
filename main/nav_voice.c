/* Drive mode's mouth. See nav_voice.h. */
#include "nav_voice.h"
#include "sdkconfig.h"
#if CONFIG_BUDDY_NAV_SPEAK
#include "audio.h"
#include "nav_clip.h"
#include "voice.h"

#include <string.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "nav_voice";

extern const uint8_t k_bin[]     asm("_binary_nav_voice_bin_start");
extern const uint8_t k_bin_end[] asm("_binary_nav_voice_bin_end");

#define BITE       (AUDIO_SAMPLE_RATE / 50)     /* 20 ms */
#define GAP_BITES  4                            /* between two clips of a phrase */
#define TAIL_BITES 14                           /* more than the speaker's queue holds */
#define REST_MS    600                          /* between two phrases */
#define YIELD_MS   1500                         /* the Buddy stops sooner; if not, a turn cannot wait */
#define LEAD_BITES 8                            /* after the Buddy's last word */

static TaskHandle_t s_task;
static nav_phrase_t s_phrase;                   /* the task's while s_busy */
static volatile bool s_busy, s_speaking;

static void silence(int bites)
{
    static const int16_t k_none[BITE];
    while (bites--) audio_write(k_none, BITE);
}

/* Waits for the Buddy to stop talking. How much silence to begin with. */
static int lead_in(void)
{
#if CONFIG_BUDDY_NAV_TALK
    if (voice_active()) {
        for (int ms = 0; ms < YIELD_MS && voice_active() && !voice_parked(); ms += 10)
            vTaskDelay(pdMS_TO_TICKS(10));
        return LEAD_BITES;
    }
#endif
    return 1;
}

static void run(void *arg)
{
    (void)arg;
    static int16_t pcm[BITE];
    while (1) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        s_speaking = true;              /* voice.c stops the Buddy for it */
        audio_speaker_enable(true);
        silence(lead_in());
        for (int i = 0; i < s_phrase.count; i++) {
            nav_clip_reader_t r;
            if (!nav_clip_open(&r, k_bin, k_bin_end - k_bin, s_phrase.clip[i])) continue;
            if (i) silence(GAP_BITES);
            for (size_t n; (n = nav_clip_read(&r, pcm, BITE)); ) audio_write(pcm, n);
        }
        silence(TAIL_BITES);
        s_speaking = false;
        /* A conversation switches it off itself (amp_off() in voice.c). */
        if (!voice_active()) audio_speaker_enable(false);
        vTaskDelay(pdMS_TO_TICKS(REST_MS));
        s_busy = false;
    }
}

bool nav_voice_start(void)
{
    if (nav_clip_count(k_bin, k_bin_end - k_bin) != NAV_CLIP_COUNT) {
        ESP_LOGE(TAG, "the clips are not those of this firmware: tools/bake_nav_voice.py");
        return false;
    }
    if (!audio_start_speaker()) return false;
    if (xTaskCreatePinnedToCore(run, "nav_voice", 3072, NULL, 5, &s_task, 1) != pdPASS) {
        ESP_LOGE(TAG, "no memory to speak with");
        s_task = NULL;
        return false;
    }
    return true;
}

bool nav_voice_speaking(void) { return s_speaking; }

bool nav_voice_idle(void) { return s_task && !s_busy; }

void nav_voice_say(const nav_phrase_t *p)
{
    if (!nav_voice_idle()) return;
    s_phrase = *p;
    s_busy = true;
    xTaskNotifyGive(s_task);
}

#endif /* CONFIG_BUDDY_NAV_SPEAK */
