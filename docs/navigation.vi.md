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

**Chỉ dùng với Buddy Nav.** App khác gửi dữ liệu vào thì mạch tự ngắt, vì mạch chỉ nối được một app một lúc. Chưa có app cho iPhone.

## Thử mà không cần lái xe

- `python tools/nav_sim.py`: máy tính có Bluetooth đóng vai điện thoại, gửi một chuyến đi giả vào mạch (cần `pip install bleak`). Thêm `--drop` để thử mất kết nối giữa chừng.
- `bash tools/nav_check.sh`: kiểm tra phần đọc gói tin, không cần mạch.
