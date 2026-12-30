# Chế độ lái xe: xem chỉ đường trên mạch

Mạch hiện hướng rẽ, khoảng cách, tên đường và giờ đến khi Google Maps đang chỉ đường, hoặc tốc độ, tốc độ tối đa và cảnh báo của Waze, nhận qua Bluetooth từ điện thoại Android. Bản đầy đủ và mô tả gói tin: [navigation.md](navigation.md).

## Cài điện thoại (một lần)

1. Cài **Buddy Nav**, app của mình, ở thư mục `BuddyNav` cạnh repo này. Cách cài và cấp quyền: `README.md` trong thư mục đó.
2. Khi mạch đang chạy, **giữ BTN2 3 giây**, tới khi màn hình đổi và hiện Buddy đội nón, "Open Buddy Nav" kèm số serial. Giữ BTN2 trong lúc bật nguồn cũng được. BTN2 là nút SW702; chữ in trên mạch ghi "IO21" nhưng thực tế nối vào IO1.
3. Trong app bấm **Kết nối**. **Không** ghép đôi trong phần Bluetooth của điện thoại.
4. Bấm **Chạy thử** để xem chuyến đi giả.

App đọc thông báo chỉ đường của Google Maps rồi gửi vào mạch. App cũng dùng được với **Waze**: mạch hiện biển cảnh báo, tốc độ và tốc độ tối đa; khi Waze (hoặc Google Maps) đang chỉ đường thì đổi qua lại với màn hình chỉ đường, mỗi bên 3 giây. Điện thoại phải sáng màn hình và để Waze ở trước. Mũi tên của Waze là hình vẽ nên thường không đọc được: mạch hiện khoảng cách và tên đường.

## Khi đi

1. Giữ BTN2 3 giây, bấm **Kết nối** trong Buddy Nav. Khi kết nối xong, màn hình hiện "Phone connected".
2. Bắt đầu chỉ đường trong Google Maps hoặc Waze, trước khi xe chạy.
3. Muốn về lại mặt Buddy: giữ BTN2 3 giây lần nữa, hoặc tắt rồi bật nguồn.

| Màn hình | Nghĩa là |
| --- | --- |
| Buddy đội nón, Open Buddy Nav + serial | Chưa có điện thoại kết nối |
| Phone connected / Open Waze or Maps | Đã kết nối, chưa có chuyến đi (hoặc chuyến vừa kết thúc) |
| Mũi tên, khoảng cách, tên đường | Chỗ rẽ tiếp theo; đổi màu cam khi còn từ 100 m trở xuống |
| Số lớn, km/h, vòng đỏ có số | Waze: tốc độ hiện tại, đổi đỏ khi vượt quá; vòng đỏ là tốc độ tối đa. `--`: Waze không hiện tốc độ (đứng yên hoặc chưa có GPS). Không có vòng đỏ: Waze không hiện giới hạn |
| Biển báo và dòng chữ bên dưới | Điều Waze đang cảnh báo và còn bao xa. Dấu "!" là loại app chưa có hình riêng, xem dòng chữ |
| Open Waze again on the phone | Waze không còn trên màn hình điện thoại nên không đọc được |
| Vòng tròn thay cho mũi tên | Chưa nhận được hình mũi tên của chỗ rẽ này |
| Phone disconnected | Mất kết nối giữa chuyến. Mũi tên bị ẩn vì đã cũ. Sau 60 giây quay về màn hình chờ |

## Mạch đọc gì

Mạch đọc câu ngắn tiếng Việt đã thu sẵn trong firmware, không cần Internet. Mạch không đọc tên đường. Âm lượng theo mức đang đặt của Buddy.

| Khi nào | Đọc |
| --- | --- |
| App Buddy Nav vừa kết nối | "Đã kết nối điện thoại." |
| Còn 1 km tới chỗ rẽ (nếu lúc đầu còn xa hơn) | "Còn một ki lô mét, rẽ trái." |
| Còn 350 m trở xuống | "Còn ba trăm mét, rẽ trái." |
| Còn 60 m trở xuống | "Rẽ trái." |
| Waze cảnh báo | "Phía trước ba trăm mét, có camera." Mỗi cảnh báo đọc một lần |
| Vượt tốc độ tối đa từ 3 km/h, quá 2 giây | "Bạn đang chạy quá tốc độ." Nhắc lại mỗi phút nếu vẫn vượt |
| Mất điện thoại quá 3 giây giữa chuyến | "Mất kết nối điện thoại." |

Khi không rõ rẽ hướng nào, mạch chỉ nói "Đến chỗ rẽ", không đoán trái hay phải. Khi điện thoại không cho biết khoảng cách, mạch nói một lần "Tiếp theo, rẽ phải"; không rõ cả hướng thì im lặng. Google Maps và Waze cũng tự đọc trên điện thoại, nên tắt tiếng một bên.

## Nói chuyện với Buddy khi lái xe

Phần này cần Internet. Mạch chỉ nhớ một mạng Wi-Fi, là mạng đã cài lúc thiết lập. Trên xe, mạng đó phải là điểm phát Wi-Fi của điện thoại: đặt tên và mật khẩu điểm phát giống mạng đã cài, hoặc thiết lập lại mạch bằng điểm phát. Không có mạng thì phần chỉ đường và đọc câu vẫn chạy.

Khi sẵn sàng, cuối màn hình chờ hiện `Say "Jarvis"`. Nói "Jarvis", hoặc bấm nhanh BTN2 (giữ 3 giây vẫn là thoát). Vòng màu quanh mép màn hình: xám là đang kết nối, xanh lá là đang nghe, vàng là đang nghĩ, xanh dương là đang nói, đỏ là lỗi. Câu chỉ đường được ưu tiên: Buddy ngừng ở chỗ nghỉ gần nhất, hoặc sau khoảng một giây nếu không có chỗ nghỉ, rồi nói tiếp phần còn lại khi câu chỉ đường đã đọc xong. Trong lúc đó mạch không nghe.

**Chỉ dùng với Buddy Nav.** App khác gửi dữ liệu vào thì mạch tự ngắt, vì mạch chỉ nối được một app một lúc. Chưa có app cho iPhone.

## Thử mà không cần lái xe

- `python tools/nav_sim.py`: máy tính có Bluetooth đóng vai điện thoại, gửi một chuyến đi giả vào mạch (cần `pip install bleak`). Thêm `--drop` để thử mất kết nối giữa chừng.
- `bash tools/nav_check.sh`: kiểm tra phần đọc gói tin và câu đọc ra loa, không cần mạch.
