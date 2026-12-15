# nRF5-ePaper

**English** · [Tiếng Việt](#tiếng-việt)

Firmware and a web control page that turn an nRF51/nRF52 e-paper price tag into a calendar, a clock or a small picture frame. Everything is done over Bluetooth from a browser; no app and no cable.

This is a fork of [tsl0922/EPD-nRF5](https://github.com/tsl0922/EPD-nRF5). It adds:

- 2.13" (250×128) three-colour tags such as the Alibaba Cloud `AESL0290C` (nRF52810)
- calendar and clock layouts in **Vietnamese, English or Chinese**: two builds for the 2.13" tags, **Latin** `vi` (Vietnamese + English) and `zh` (Chinese only), since all three do not fit in flash; both have the Random mode
- holidays of Vietnam, the United States or China (following the language) and a "next holiday" line
- Vietnamese lunar calendar (UTC+7); lunar info can be turned off
- week starting on Sunday or Monday, 180° rotation
- a clock that changes the minute without flashing the whole screen
- a redesigned control page in English, Vietnamese and Chinese

> [!WARNING]
> The firmware builds in CI, but the 2.13" support has **not been tested on a real tag yet**. Flashing replaces the firmware that is on the tag and there is no way back without a debug probe (SWD).

| Front | Back |
| --- | --- |
| ![Clock and calendar on two tags](docs/images/tag-front.jpg) | ![Label of the tag](docs/images/tag-back.jpg) |

![Layouts in Vietnamese, English and Chinese](docs/images/layouts.png)

## 1. Connect

1. Open **https://ptrinh.github.io/nRF5-ePaper/** in a browser with Web Bluetooth:
   - computer or Android: Chrome or Edge
   - iPhone / iPad: the [Bluefy](https://apps.apple.com/app/bluefy-web-ble-browser/id1492822055) browser (Safari does not support Web Bluetooth)
2. Turn Bluetooth on and keep the tag within a few metres.
3. Press **Connect** and pick the device named `NRF_EPD_xxxx`.
4. The page sets the tag's clock when it connects. Then choose **Calendar mode** or **Clock mode**, and set the display language, the first day of the week, lunar info and rotation.

![Control page](docs/images/web.jpg)

If the tag is not in the list: move closer, check the battery (2× CR2450 in the `AESL0290C`), and make sure no other phone or tab is connected to it.

## 2. Update / flash the firmware

Tags that already run this project's bootloader (it advertises as `NRF_EPD_xxxx` and accepts the package) update over Bluetooth as below. Tags sold with another firmware, like the `AESL0290C` from Shopee, have a bootloader with another key: nRF Connect then stops with **"Invalid object"**, and the first flash has to be done over SWD (J-Link, ST-Link, DAPLink): erase the chip and write `epd-2.13-vi-full.hex` (or `-zh-`) from the release. After that, Bluetooth updates work.

1. Download `epd-2.13-vi-ota.zip` (or `epd-2.13-zh-ota.zip`) from the **Firmware** section of the control page, or the [releases](https://github.com/ptrinh/nRF5-ePaper/releases).
2. Install **nRF Connect for Mobile** or **nRF Device Firmware Update** (Nordic Semiconductor, iOS and Android) and copy the zip to the phone.
3. In nRF Connect: scan, connect to `NRF_EPD_xxxx`, press **DFU**, choose the `-ota.zip` file and wait for 100%. The tag restarts by itself.
4. Open the control page and connect again. The first time on a 2.13" tag: open **Developer mode** (link at the bottom of the page), choose the driver **2.13" (3-color, SSD1680)** and press **OK**. If the picture is upside down, turn on **Rotate 180°**.

Notes:

- The bootloader only accepts a package whose version is not older than the installed one, and only packages signed with the key of the installed bootloader.
- Try one tag first.

## 3. Send a picture

1. Connect (step 1).
2. In **Send image**, press **Choose File** and pick a picture. It is cropped and scaled to the screen; drag to adjust.
3. Choose the dithering algorithm and tune strength and contrast until the preview looks right. Pictures with strong contrast work best; a three-colour screen only has black, white and red.
4. Optional: draw or add text on the preview with the brush, eraser and text tools.
5. Press **Send image** and wait for the screen to refresh (about 15 seconds on a three-colour screen).

The picture stays until you send another one or switch back to calendar or clock mode.

## More

- [Command-line tool](tools/epd-cli/README.md) to send pictures from a script, a cron job or an AI agent
- [Supported devices](docs/devices.md)
- [Building and development](docs/develop.md)

## Acknowledgments

- [tsl0922/EPD-nRF5](https://github.com/tsl0922/EPD-nRF5), the original project
- [ZinggJM/GxEPD2](https://github.com/ZinggJM/GxEPD2), [waveshareteam/e-Paper](https://github.com/waveshareteam/e-Paper), [atc1441/ATC_TLSR_Paper](https://github.com/atc1441/ATC_TLSR_Paper)
- Lunar calendar algorithm by Ho Ngoc Duc; fonts: Arimo (Apache 2.0), WenQuanYi

---

# Tiếng Việt

[English](#nrf5-epaper) · **Tiếng Việt**

Firmware và trang điều khiển web biến nhãn giá giấy điện tử dùng chip nRF51/nRF52 thành lịch, đồng hồ hoặc khung ảnh nhỏ. Mọi thao tác làm qua Bluetooth ngay trên trình duyệt, không cần cài app hay cắm dây.

Đây là bản fork của [tsl0922/EPD-nRF5](https://github.com/tsl0922/EPD-nRF5), bổ sung:

- nhãn 2.13" (250×128) ba màu như Alibaba Cloud `AESL0290C` (nRF52810)
- giao diện lịch và đồng hồ bằng **tiếng Việt, tiếng Anh hoặc tiếng Trung**: hai bản cho nhãn 2.13", **Latin** `vi` (Việt + Anh) và `zh` (chỉ tiếng Trung), vì cả ba không vừa bộ nhớ; cả hai đều có chế độ Ngẫu nhiên
- ngày lễ Việt Nam, Mỹ hoặc Trung Quốc (theo ngôn ngữ) và dòng "Ngày lễ tiếp"
- âm lịch Việt Nam (GMT+7); có thể tắt phần âm lịch
- đầu tuần là Chủ nhật hoặc Thứ hai, xoay màn hình 180°
- đồng hồ đổi phút mà không nháy cả màn hình
- trang điều khiển thiết kế lại, có tiếng Việt, tiếng Anh và tiếng Trung

> [!WARNING]
> Firmware đã build được trên CI, nhưng phần hỗ trợ màn 2.13" **chưa được thử trên nhãn thật**. Nạp firmware sẽ thay firmware đang có trên nhãn và không khôi phục lại được nếu không có mạch nạp (SWD).

## 1. Kết nối

1. Mở **https://ptrinh.github.io/nRF5-ePaper/** bằng trình duyệt có Web Bluetooth:
   - máy tính hoặc Android: Chrome hoặc Edge
   - iPhone / iPad: trình duyệt [Bluefy](https://apps.apple.com/app/bluefy-web-ble-browser/id1492822055) (Safari không hỗ trợ Web Bluetooth)
2. Bật Bluetooth và để nhãn trong vòng vài mét.
3. Bấm **Kết nối** rồi chọn thiết bị tên `NRF_EPD_xxxx`.
4. Trang web tự chỉnh giờ cho nhãn khi kết nối. Sau đó chọn **Chế độ lịch** hoặc **Chế độ đồng hồ**, rồi chọn ngôn ngữ màn hình, ngày đầu tuần, âm lịch và xoay màn hình.

Nếu không thấy nhãn trong danh sách: để gần hơn, kiểm tra pin (`AESL0290C` dùng 2 viên CR2450), và chắc rằng không có điện thoại hay tab nào khác đang kết nối với nhãn.

## 2. Cập nhật / nạp firmware

Nhãn đã có bootloader của dự án này (tên `NRF_EPD_xxxx` và nhận gói) thì cập nhật qua Bluetooth như dưới. Nhãn bán kèm firmware khác, như `AESL0290C` trên Shopee, có bootloader dùng khoá khác: nRF Connect sẽ dừng với lỗi **"Invalid object"**, và lần nạp đầu phải dùng dây SWD (J-Link, ST-Link, DAPLink): xoá chip rồi ghi file `epd-2.13-vi-full.hex` (hoặc `-zh-`) trong bản phát hành. Từ đó về sau cập nhật qua Bluetooth được.

1. Tải `epd-2.13-vi-ota.zip` (hoặc `epd-2.13-zh-ota.zip`) ở mục **Firmware** trên trang điều khiển, hoặc trang [Releases](https://github.com/ptrinh/nRF5-ePaper/releases).
2. Cài **nRF Connect for Mobile** hoặc **nRF Device Firmware Update** (Nordic Semiconductor, có trên iOS và Android) và chép file zip vào điện thoại.
3. Trong nRF Connect: quét, kết nối `NRF_EPD_xxxx`, bấm **DFU**, chọn the `-ota.zip` file và chờ tới 100%. Nhãn tự khởi động lại.
4. Mở trang điều khiển và kết nối lại. Lần đầu với nhãn 2.13": mở **Chế độ nhà phát triển** (link cuối trang), chọn driver **2.13" (3-color, SSD1680)** rồi bấm **OK**. Nếu hình bị ngược, bật **Xoay 180°**.

Lưu ý:

- Bootloader chỉ nhận gói có phiên bản không cũ hơn bản đang cài, và chỉ nhận gói ký bằng khoá của bootloader đang cài.
- Nên thử trên một nhãn trước.

## 3. Gửi ảnh lên màn hình

1. Kết nối (bước 1).
2. Ở mục **Gửi ảnh**, bấm **Choose File** và chọn ảnh. Ảnh được cắt và co cho vừa màn hình; kéo để chỉnh.
3. Chọn thuật toán dither, chỉnh cường độ và tương phản tới khi bản xem trước vừa ý. Ảnh tương phản mạnh cho kết quả tốt nhất; màn ba màu chỉ có đen, trắng và đỏ.
4. Tuỳ chọn: vẽ hoặc thêm chữ lên bản xem trước bằng bút, tẩy và công cụ chữ.
5. Bấm **Gửi ảnh** và chờ màn hình làm mới (khoảng 15 giây với màn ba màu).

Ảnh giữ nguyên tới khi bạn gửi ảnh khác hoặc chuyển lại chế độ lịch hay đồng hồ.

## Xem thêm

- [Công cụ dòng lệnh](tools/epd-cli/README.md) để gửi ảnh từ script, cronjob hoặc AI agent
- [Thiết bị hỗ trợ](docs/devices.md)
- [Build và phát triển](docs/develop.md)
