<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/logo-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="docs/images/logo.svg">
  <img src="docs/images/logo.svg" alt="Swift note S" width="108">
</picture>

# Swift note S

**Viết tự nhiên. Nét mực bắt kịp tốc độ bút.**

Ứng dụng ghi chú viết tay và đọc/chú thích PDF độ trễ cực thấp, được xây dựng hoàn toàn bằng **Rust + C++20** dành cho sinh viên, giảng viên, người nghiên cứu và những ai quen làm việc trực tiếp với bút cảm ứng.

[![CI](https://github.com/nguyennguyenplus-source/swiftnotes/actions/workflows/ci.yml/badge.svg)](https://github.com/nguyennguyenplus-source/swiftnotes/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/nguyennguyenplus-source/swiftnotes?include_prereleases&style=flat&label=release&color=007AFF)](https://github.com/nguyennguyenplus-source/swiftnotes/releases)
[![Platform](https://img.shields.io/badge/platform-Windows%2010%2F11%20%7C%20Linux%20x64-18181B?style=flat)](#tải-về--bắt-đầu-nhanh)
[![Installer](https://img.shields.io/badge/win64%20setup-~1.7%20MB-2E7D32?style=flat)](#tải-về--bắt-đầu-nhanh)
[![Idle CPU](https://img.shields.io/badge/idle%20CPU-0%25-007AFF?style=flat)](#vì-sao-lại-là-swift-note-s)
[![License](https://img.shields.io/badge/license-PolyForm%20NC%201.0.0-6E6E73?style=flat)](LICENSE)

[English](README.md) | **Tiếng Việt**

[Trang chủ Website](https://nguyennguyenplus-source.github.io/swiftnotes/) · [Tải về](#tải-về--bắt-đầu-nhanh) · [Tính năng](#tính-năng-nổi-bật) · [Định dạng hỗ trợ](#định-dạng-hỗ-trợ) · [Phím tắt](#phím-tắt) · [Lộ trình](#lộ-trình--giới-hạn-hiện-tại) · [Hỏi đáp](#hỏi-đáp-thường-gặp) · [Góp ý & Báo lỗi](#góp-ý--báo-lỗi)

<br>

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/hero-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="docs/images/hero-light.png">
  <img src="docs/images/hero-light.png" alt="Không gian làm việc Swift note S" width="960">
</picture>

<sub>Tự động thích ứng theo giao diện Sáng / Tối của GitHub · Hình minh họa: nét mực vector 240Hz, hình học 3D &amp; Chế độ Bảng đen không phá hủy nét gốc</sub>

</div>

> [!NOTE]
> **Public Beta (`v0.9.7`) — Windows 10/11 & Linux x64:** **Swift note S** đã sẵn sàng cho nhu cầu ghi chép hằng ngày, chú thích giáo trình PDF dung lượng lớn và làm việc đa tab. Mọi góp ý, báo lỗi hay đề xuất tính năng đều được ghi nhận tại [GitHub Issues](https://github.com/nguyennguyenplus-source/swiftnotes/issues). *(Hiện chưa hỗ trợ macOS, iPadOS và Android.)*

---

## Vì sao lại là Swift note S?

Nhiều ứng dụng ghi chú hiện nay được đóng gói trên nền trình duyệt web (Electron), tiêu tốn hàng trăm MB RAM, có độ trễ khi viết nhanh hoặc buộc người dùng phụ thuộc vào dịch vụ đám mây trả phí. **Swift note S** đi theo hướng hoàn toàn ngược lại — một ứng dụng desktop thuần native, tối giản và nhẹ:

| Tiêu chí | Swift note S (`v0.9.7`) | Ý nghĩa thực tế |
|---|---|---|
| **Dung lượng cực gọn** | **~1.7 MB** bộ cài Windows · **~2.1 MB** bản Portable ZIP (không cần DLL ngoài) | Tải về trong vài giây, khởi động tức thì; cài cho từng người dùng hoặc chép vào USB chạy ngay |
| **Tiêu thụ CPU khi nghỉ** | **0.0%** (vòng chờ `INFINITE`) | Không chạy tiến trình ngầm khi bạn ngừng viết — tiết kiệm pin tối đa cho laptop |
| **Xử lý bút & GPU** | **240Hz+** qua `WM_POINTER` / Wayland | Direct2D 1.3 `ID2D1Ink` (Windows) · GTK4 `GskVulkan` / Cairo (Linux) kèm dự đoán đầu ngòi |
| **Độ khớp mực ướt – khô** | Sai số **0.00 px** (zoom 25%–800%) | Nét đang vẽ và nét đã lưu dùng chung công thức Bezier và đường cong lực nhấn |
| **Đọc PDF dung lượng lớn** | **1.300+ trang** với bộ đệm LRU giới hạn | Mở giáo trình nặng dưới `< 20 ms`, hỗ trợ chia đôi màn hình, Mục lục & xuất PDF vector |
| **Đa tab, đa cửa sổ & In ấn** | **Tối đa 12 tab + Nhiều cửa sổ + `Ctrl+P`** | Chuyển đổi tài liệu nhanh gọn và in thẳng ra máy in với nền trắng sạch tiết kiệm mực |
| **Lưu trữ & Quyền riêng tư** | **100% Ngoại tuyến** với định dạng mở `.swnote` | Không thu thập dữ liệu; tùy chọn mã hóa đầu cuối **E2EE** (`Argon2id + AES-256-GCM`) & Cloud Vault |

---

## Tải về & Bắt đầu nhanh

Toàn bộ bộ cài **Windows**, **Linux**, bản chạy trực tiếp (Portable) và mã kiểm tra SHA-256 đều được phát hành công khai tại [**GitHub Releases (`v0.9.7`)**](https://github.com/nguyennguyenplus-source/swiftnotes/releases/latest) — không cần tài khoản, không quảng cáo.

| Nền tảng | Gói phát hành | Dung lượng | Phù hợp cho | Liên kết tải (`v0.9.7`) |
|---|---|---:|---|---|
| **Windows 10 / 11 (`x64`)** | **Bộ cài đặt (`.exe`)** | ~1.7 MB | Khuyên dùng — cài nhanh không cần quyền Admin, tự tạo shortcut & gắn đuôi `.swnote` | [Tải `SwiftNoteS-v0.9.7-win64-setup.exe`](https://github.com/nguyennguyenplus-source/swiftnotes/releases/download/v0.9.7/SwiftNoteS-v0.9.7-win64-setup.exe) |
| **Windows 10 / 11 (`x64`)** | **Bản Portable (`.zip`)** | ~2.1 MB | Không cần cài đặt / chạy trên USB hoặc máy công ty khóa quyền cài app | [Tải `SwiftNoteS-v0.9.7-win64.zip`](https://github.com/nguyennguyenplus-source/swiftnotes/releases/download/v0.9.7/SwiftNoteS-v0.9.7-win64.zip) |
| **Linux Ubuntu / Zorin / Debian (`x64`)** | **Gói Debian (`.deb`)** | ~3.1 MB | Khuyên dùng — tự cài thư viện phụ thuộc, thêm vào menu ứng dụng & gắn đuôi `.swnote` | [Tải `swiftnote_0.9.7_amd64.deb`](https://github.com/nguyennguyenplus-source/swiftnotes/releases/download/v0.9.7/swiftnote_0.9.7_amd64.deb) |
| **Linux phổ thông (`x64`)** | **Bản nén (`.tar.gz`)** | ~4.0 MB | Fedora, Arch, openSUSE hoặc giải nén chạy từ thư mục riêng | [Tải `SwiftNoteS-v0.9.7-linux-x64.tar.gz`](https://github.com/nguyennguyenplus-source/swiftnotes/releases/download/v0.9.7/SwiftNoteS-v0.9.7-linux-x64.tar.gz) |

### Windows 10 / 11 (`x64`)

#### Cách 1: Dùng bộ cài đặt `.exe` *(Khuyên dùng)*
1. Tải về [**`SwiftNoteS-v0.9.7-win64-setup.exe`**](https://github.com/nguyennguyenplus-source/swiftnotes/releases/download/v0.9.7/SwiftNoteS-v0.9.7-win64-setup.exe).
2. Nhấp đúp để cài đặt (cài vào `%LOCALAPPDATA%\Programs\SwiftNoteS`, **không yêu cầu quyền Administrator / UAC**).
3. Hỗ trợ sẵn giao diện cài đặt **Tiếng Việt / Tiếng Anh**, tự tạo biểu tượng ngoài Desktop / Start Menu và liên kết file **`.swnote`**.
4. **Tự động cập nhật:** Khi có phiên bản mới trên GitHub, ứng dụng tự kiểm tra và tải ngầm bộ cài về, xác thực SHA-256 rồi hiện nút **Khởi động lại để cập nhật** ngay trong app (có thể kiểm tra thủ công trong *Cài đặt → Giao diện*).

#### Cách 2: Bản Portable `.zip` *(Không cần cài đặt)*
1. Tải về [**`SwiftNoteS-v0.9.7-win64.zip`**](https://github.com/nguyennguyenplus-source/swiftnotes/releases/download/v0.9.7/SwiftNoteS-v0.9.7-win64.zip).
2. Giải nén vào thư mục bất kỳ (ví dụ `D:\Apps\SwiftNoteS\`) rồi chạy **`SwiftNoteS.exe`**.
3. *(Tùy chọn)* Nhấp chuột phải vào `register-swnote-assoc.ps1` → **Run with PowerShell** nếu muốn mở file `.swnote` bằng cách nhấp đúp mà không cần quyền Admin.

> [!IMPORTANT]
> **Lưu ý về Windows SmartScreen:** Vì **Swift note S** là dự án mã nguồn mở miễn phí, chưa mua chứng chỉ ký số thương mại (Authenticode), Windows Defender SmartScreen có thể hiện cảnh báo *"Windows protected your PC"* ở lần chạy đầu tiên. Bạn chỉ cần bấm **More info → Run anyway**. Mọi bản phát hành đều được biên dịch công khai trên GitHub Actions từ mã nguồn này và đi kèm file `.sha256` để bạn đối chiếu bằng PowerShell:
> ```powershell
> Get-FileHash .\SwiftNoteS-v0.9.7-win64-setup.exe -Algorithm SHA256
> ```

---

### Linux (`x64` — Ubuntu 24.04, Zorin OS 18, Debian, Fedora, Arch…)

#### Cách 1: Cài gói `.deb` *(Khuyên dùng cho Ubuntu / Zorin OS / Debian)*
1. Tải về [**`swiftnote_0.9.7_amd64.deb`**](https://github.com/nguyennguyenplus-source/swiftnotes/releases/download/v0.9.7/swiftnote_0.9.7_amd64.deb).
2. Cài qua terminal (tự động kéo các thư viện GTK4, Cairo, Pango, Poppler cần thiết và tích hợp vào menu):
   ```bash
   sudo apt update
   sudo apt install ./swiftnote_0.9.7_amd64.deb
   ```
3. Mở **Swift note S** từ menu ứng dụng hoặc gõ `SwiftNoteS` trong terminal.

#### Cách 2: Bản nén `.tar.gz` *(Fedora, Arch hoặc chạy thủ công)*
1. Cài đặt các thư viện nền (chỉ cần làm 1 lần):
   - **Ubuntu / Zorin OS / Debian:**
     ```bash
     sudo apt update && sudo apt install -y libgtk-4-1 libcairo2 libpango-1.0-0 libpangocairo-1.0-0 libfontconfig1 libpoppler-glib8
     ```
   - **Fedora:**
     ```bash
     sudo dnf install -y gtk4 cairo pango fontconfig poppler-glib
     ```
   - **Arch Linux:**
     ```bash
     sudo pacman -S --needed gtk4 cairo pango fontconfig poppler-glib
     ```
2. Tải và giải nén [**`SwiftNoteS-v0.9.7-linux-x64.tar.gz`**](https://github.com/nguyennguyenplus-source/swiftnotes/releases/download/v0.9.7/SwiftNoteS-v0.9.7-linux-x64.tar.gz):
   ```bash
   tar -xzf SwiftNoteS-v0.9.7-linux-x64.tar.gz
   cd SwiftNoteS-v0.9.7-linux-x64
   ./SwiftNoteS
   ```
   - **Mẹo về GPU & Máy ảo (VM):** Trên máy thật có GPU, ứng dụng tự nhận Vulkan (`libvulkan.so.1`) để chạy `GskVulkan`. Trên máy ảo không bật tăng tốc 3D, app tự chuyển về Cairo — hoặc bạn có thể chỉ định thủ công bằng `--renderer=cairo` / `--renderer=vulkan`.

> **Hỗ trợ phần cứng:** Tương thích tốt với các loại bút Windows Ink và Linux `libinput` (Surface Pen, Wacom, Huion, XP-Pen, bút cảm ứng Lenovo/HP), đồng thời dùng đầy đủ với chuột và bàn di chuột.

---

## Tính năng nổi bật

### Mực viết 240Hz tự nhiên, 4 loại ngòi & bảng màu tùy chỉnh

Hỗ trợ **Bút mực (Pen)**, **Bút chì (Pencil)** có vân than tự nhiên, **Bút thư pháp (Calligraphy)** vát ngòi và **Bút dạ quang (Highlighter)** đầu tròn / vuông nằm chìm dưới lớp chữ. Bạn có thể lưu **10 ô bút nhanh**, chọn kiểu nét (`Liền`, `Nét đứt`, `Chấm`), pha màu tự do theo hệ HSV/RGBA kèm **Danh sách màu đã lưu**, và bật **Bộ ổn định nét (Stabilizer)** giữ nguyên các góc nhọn khi viết nhanh.

<div align="center">
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/writing-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="docs/images/writing-light.png">
  <img src="docs/images/writing-light.png" alt="Bốn loại ngòi bút và bảng cấu hình bút" width="880">
</picture>
</div>

- **Tẩy thông minh:** Tẩy từng đoạn nét (Segment) hoặc tẩy nguyên nét, chế độ **Chỉ tẩy nét chì**, tự động **Quay lại bút sau khi tẩy**, và cử chỉ **Gạch xóa nhanh (Scribble-to-Erase)** có thể hoàn tác chỉ với 1 lần `Ctrl+Z`.
- **Tùy chỉnh độ nhạy lực nhấn (`Gamma 0.40 – 2.20`):** Tinh chỉnh cảm giác nặng/nhẹ tay trực quan trên biểu đồ trong Cài đặt.
- **Dự đoán đầu ngòi (Nib Prediction):** Giảm cảm giác trễ thị giác khi kéo bút nhanh mà không làm sai lệch hình dạng nét gốc.

---

### Hình học STEM, khối 3D & Thước kẻ / Thước đo góc

Vẽ tay rồi giữ nhẹ đầu bút (**Hold-to-Shape**) để tự nắn thành đường thẳng, hình tròn, hình chữ nhật — hoặc chọn nhanh từ **14 hình khối dựng sẵn** gồm trục tọa độ 2D và **khối Lập phương / Hình chóp 3D** có nét khuất tự động. Kết hợp cùng **7 mẫu giấy** (`Ô ly toán`, `Kẻ ngang`, `Chấm bi`, `Cornell`, **`Lưới 3D Isometric`**, **`Khuông nhạc`**, `Trắng`) và **Thước thẳng / Thước đo góc (`R`)** tự hít theo nấc 15°.

<div align="center">
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/shapes-ruler-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="docs/images/shapes-ruler-light.png">
  <img src="docs/images/shapes-ruler-light.png" alt="Hình học 3D trên giấy Isometric và thước đo góc 30 độ" width="880">
</picture>
</div>

---

### Đa tab, Đa cửa sổ, Chia đôi màn hình, PDF 1.300+ trang & In trực tiếp

Mở cùng lúc tối đa **12 tài liệu trên thanh Tab** (`Ctrl+T` / `Ctrl+W` / `Ctrl+Tab` / `Ctrl+1–9`) hoặc tách cửa sổ mới (`Ctrl+Shift+N`) với bản nháp khôi phục độc lập. Các giáo trình PDF hàng nghìn trang mở gần như tức thì nhờ cơ chế tải trang theo vùng nhìn, hỗ trợ **Mục lục PDF (`Outline`)**, chèn trang trắng xen kẽ vào giữa PDF, và **Chia đôi màn hình (`Ctrl+\`)** kèm nút chép nhanh văn bản từ trang PDF.

<div align="center">
<img src="docs/images/splitview-pdf.png" alt="Chế độ chia đôi màn hình với giáo trình Giải tích 1357 trang và ghi chú viết tay" width="880">
</div>

- **In ấn trực tiếp (`Ctrl+P`):** Xuất thẳng ra hộp thoại in của Windows (300 DPI) và Linux GTK4 với nền trắng sạch tiết kiệm mực, kể cả khi bạn đang soạn thảo ở Chế độ Bảng đen.
- **Xuất PDF Vector giữ nguyên văn bản gốc (`Ctrl+Shift+E`):** Ghép trực tiếp nét mực, hình khối và chữ Unicode lên trang PDF gốc mà không biến chữ PDF thành ảnh mờ.
- **Ghi âm đồng bộ theo nét viết (`Ctrl+Shift+R`):** Thu âm bài giảng lưu gọn trong file `.swnote`; khi phát lại, từng nét viết sẽ phát sáng đúng thời điểm bạn đã ghi.
- **Kéo & Thả tiện lợi:** Kéo một hoặc nhiều file `.swnote`, `.pdf`, `.xopp` vào cửa sổ để mở sang tab mới, hoặc kéo ảnh (`.png`, `.jpg`, `.bmp`, `.gif`, `.webp`) thả thẳng vào trang để chèn, xoay và cắt ảnh không phá hủy gốc.

---

### Chế độ Bảng đen không phá hủy nét gốc (Blackboard Mode)

Nhấn **`B`** bất cứ lúc nào để chuyển qua lại giữa giấy trắng ban ngày và **Bảng đen** dịu mắt vào ban đêm. Mực đen và xám tự động đảo sang trắng phấn, trong khi các màu xanh, đỏ, vàng và bút dạ quang vẫn giữ độ tươi tự nhiên. Dữ liệu nét mực gốc không hề bị thay đổi, nên bạn vẫn có thể in hoặc xuất ra bản **PDF nền trắng** chuẩn mực bất kỳ lúc nào.

<table>
<tr>
<td align="center" width="50%">
<img src="docs/images/hero-light.png" alt="Chế độ Giấy sáng"><br>
<sub><b>Giấy sáng (Light Mode)</b> · Sẵn sàng cho in ấn</sub>
</td>
<td align="center" width="50%">
<img src="docs/images/hero-dark.png" alt="Chế độ Bảng đen"><br>
<sub><b>Bảng đen (<code>B</code>)</b> · Giảm chói khi học đêm</sub>
</td>
</tr>
</table>

---

### Chọn đối tượng thông minh, Đổi màu RGBA, Dãn dòng & LaTeX ngoại tuyến

Dùng khung chọn chữ nhật (`S`) hoặc khoanh tự do Lasso (`L`) để gom chung nét bút, hình học, khung chữ và ảnh; thanh công cụ nổi cho phép đổi màu nhanh **hoặc pha màu RGBA tùy ý (`+ Lưu`)**, nhân bản, xoay và xóa. Khi cần thêm chỗ trống giữa trang, dùng **Dãn dòng dọc (`V`)** để đẩy toàn bộ nội dung bên dưới xuống chỉ bằng một thao tác kéo.

<div align="center">
<img src="docs/images/select-text.png" alt="Chọn đa đối tượng, thanh công cụ nổi và gõ tiếng Việt" width="880">
</div>

- **Công thức Toán LaTeX ngoại tuyến (`$...$` & `$$...$$`):** Gõ công thức trực tiếp trong khung văn bản (ví dụ `$\int_{-\infty}^{\infty} e^{-x^2} dx = \sqrt{\pi}$`), hiển thị sắc nét trên trang viết và khi xuất PDF; nhấp đúp để sửa lại mã LaTeX gốc.
- **Hỗ trợ Tiếng Việt đầy đủ:** Gõ tiếng Việt mượt với **UniKey, EVKey, Windows Telex/VNI** (Windows) và **Fcitx5 / IBus** (Linux); tìm kiếm **không phân biệt dấu** (`Ctrl+F` và Thư viện vở: gõ `"giai tich"` tìm ra `"Giải tích"`); chuyển giao diện **English / Tiếng Việt** tức thì.
- **Trình chiếu (`P`) & Tập trung (`Tab`):** Đèn chỉ Laser hai chế độ (vệt sáng mờ dần hoặc Spotlight làm tối xung quanh) và chế độ Tập trung ẩn toàn bộ thanh công cụ.

---

### Tùy biến sâu, Trợ năng, Cloud Vault & Mã hóa E2EE

Mọi thiết lập được gom gọn trong hộp thoại **Cài đặt 6 mục** (`Giao diện`, `Bút & Mực`, `Phím tắt`, `Trang viết`, `Thư viện & Bảo mật`, `Trợ năng`) và lưu an toàn vào `settings.json`:

- **Trợ năng (`Cài đặt → Trợ năng`):** Chế độ **Tương phản cao WCAG AAA**, **Giảm chuyển động** (tự nhận theo hệ điều hành), **Cỡ chữ giao diện (`100% / 115% / 125%`)**, điều hướng thanh công cụ bằng phím **`F6`** và thông báo cho trình đọc màn hình.
- **Cloud Vault & Bảo mật E2EE:** Trỏ thư mục lưu trữ về **OneDrive**, **Google Drive**, Syncthing hoặc thư mục cục bộ với cơ chế **Lưu chống xung đột đám mây**, **Tự động lưu nền + Khôi phục khi tắt đột ngột**, cảnh báo **Chưa lưu thay đổi** khi đóng tab/thoát app, và tùy chọn **Mã hóa đầu cuối Zero-Knowledge** (`Argon2id + AES-256-GCM` kèm mã khôi phục 32 ký tự).

<table>
<tr>
<td align="center" width="50%">
<img src="docs/images/settings-pens.png" alt="Cài đặt Bút và Mực"><br>
<sub><b>Bút &amp; Mực</b> · Dự đoán ngòi, Gạch xóa nhanh &amp; đường cong lực nhấn</sub>
</td>
<td align="center" width="50%">
<img src="docs/images/settings-vault.png" alt="Cài đặt Thư viện và Bảo mật"><br>
<sub><b>Thư viện &amp; Bảo mật</b> · Đồng bộ Cloud &amp; mã hóa Argon2id E2EE</sub>
</td>
</tr>
</table>

---

## Định dạng hỗ trợ

| Định dạng | Mở / Nhập | Lưu / Xuất | Kéo & Thả | Ghi chú |
|---|:---:|:---:|:---:|---|
| **`.swnote`** (Định dạng gốc) | ✅ | ✅ | ✅ Mở | Gói ZIP mở chứa nét vector, PDF đính kèm, ảnh, ghi âm và mã hóa E2EE |
| **`.pdf`** | ✅ | ✅ | ✅ Mở | Đọc mượt 1.300+ trang, in trực tiếp (`Ctrl+P`) & xuất PDF Vector giữ nguyên chữ |
| **`.xopp`** (Xournal++) | ✅ | ✅ | ✅ Mở | Đọc và xuất hai chiều nhiều trang kèm file PDF nền |
| **`.png` / `.jpg` / `.bmp` / `.gif` / `.webp`** | ✅ | ✅ (`.png`) | ✅ Chèn ảnh | Chèn vào trang, cắt ảnh không phá hủy gốc; xuất PNG nền trắng hoặc Bảng đen |

---

## Phím tắt

Toàn bộ phím tắt công cụ một phím có thể đổi lại trong **Cài đặt → Phím tắt**.

| Phím tắt | Chức năng | Phím tắt | Chức năng |
|---|---|---|---|
| `I` | Công cụ Bút (`1–9`, `0` chọn nhanh) | `E` | Cục tẩy |
| `S` / `L` | Chọn khung chữ nhật / Khoanh Lasso | `G` | 14 hình học STEM & 3D |
| `T` | Khung văn bản (hỗ trợ `$...$` LaTeX) | `V` | Dãn dòng dọc |
| `R` | Thước thẳng & Thước đo góc | `P` | Đèn chỉ Laser (Vệt sáng / Spotlight) |
| `B` | Bật/Tắt Chế độ Bảng đen | `Tab` | Bật/Tắt Chế độ Tập trung |
| `N` | Thêm trang mới | `F11` | Toàn màn hình |
| `F6` | Chọn thanh công cụ bằng phím | `Ctrl+P` | In tài liệu (PDF nền trắng sạch) |
| `Ctrl+T` / `Ctrl+W` | Mở tab mới / Đóng tab | `Ctrl+Tab` / `Ctrl+1–9` | Chuyển nhanh giữa các tab |
| `Ctrl+Shift+N` | Mở cửa sổ mới | `Ctrl+\` | Bật/Tắt Chia đôi màn hình |
| `Ctrl+Shift+R` | Ghi âm / Dừng ghi âm đồng bộ | `Ctrl+F` | Tìm kiếm trong tài liệu |
| `Ctrl+B` | Hiện/Ẩn thanh trang & Mục lục | `Ctrl+S` | Lưu `.swnote` (`Ctrl+Shift+S` Lưu mới) |
| `Ctrl+Shift+E` | Xuất PDF Vector | `Ctrl+Z` / `Ctrl+Y` | Hoàn tác / Làm lại |
| `Ctrl+D` | Nhân bản vùng chọn | `Ctrl+V` | Dán ảnh hoặc chữ từ Clipboard |
| `Shift` + vẽ | Kẻ thẳng / Hít thước 15° | `Ctrl` + cuộn | Thu phóng mượt (`Ctrl+0` về 100%) |

---

## Kiến trúc & Định dạng mở `.swnote`

**Swift note S** tách biệt hoàn toàn phần lõi xử lý độc lập hệ điều hành khỏi lớp đồ họa GPU thông qua giao diện C-ABI kiểm tra bố cục bộ nhớ (`swiftnote-ffi`, ABI v9):

- **Lõi Rust (`crates/swiftnote-core`, `swiftnote-render`, `swiftnote-ffi`):** Cấu trúc tài liệu, chỉ mục không gian `rstar` R-Tree, bộ làm mượt nét giữ góc nhọn, lực nhấn, tẩy theo đoạn, nhận diện hình học, bộ dịch LaTeX ngoại tuyến, lịch sử Undo/Redo, bộ xuất PDF Vector, trích xuất mục lục/chữ PDF, tự động lưu nguyên tử và mã hóa Argon2id + AES-256-GCM.
- **Giao diện Native C++20 (`native/`):** Bộ điều khiển dùng chung (`src/app/`) kết hợp Direct3D 11 / Direct2D 1.3 + `WM_POINTER` + WinHTTP Updater trên Windows (`src/platform/win32/`) và GTK4 + `GskVulkan` / Cairo + Poppler-GLib trên Linux (`src/platform/linux/`).
- **Cấu trúc `.swnote`:** File ZIP chuẩn chứa `manifest.json`, các trang vector nén `.snpage`, file PDF gốc (`assets/pdf/<sha256>.pdf`), ảnh dán không mất dữ liệu và tệp ghi âm (`assets/audio/<sha256>.wav`).

<details>
<summary><strong>Tự biên dịch từ mã nguồn (Dành cho lập trình viên — Windows &amp; Linux)</strong></summary>

**Windows (Rust stable + Visual Studio 2022 C++ / CMake / Ninja + tùy chọn NSIS):**
```powershell
git clone https://github.com/nguyennguyenplus-source/swiftnotes.git
cd swiftnotes
cargo test --workspace --exclude swiftnote-gtk
./scripts/build-win.ps1 -Test
./scripts/package-win.ps1 -SkipBuild -Installer
```

**Linux (Rust stable + GCC/Clang + CMake + Ninja + thư viện dev GTK4/Poppler):**
```bash
sudo apt install -y build-essential cmake ninja-build pkg-config \
  libgtk-4-dev libcairo2-dev libpango1.0-dev libfontconfig-dev libpoppler-glib-dev
git clone https://github.com/nguyennguyenplus-source/swiftnotes.git
cd swiftnotes
chmod +x ./scripts/build-linux.sh ./scripts/package-linux-deb.sh ./scripts/package-linux-appimage.sh
./scripts/build-linux.sh --test
./scripts/package-linux-deb.sh
./native/build-linux/SwiftNoteS
```
*(Tùy chọn build Skia+Vulkan trên Linux: truyền thêm `-DSWIFTNOTE_SKIA_ROOT=/path/to/skia` cho CMake.)*

Xem thêm [CONTRIBUTING.md](CONTRIBUTING.md) để biết quy ước mã nguồn và quy trình kiểm thử.

</details>

---

## Lộ trình & Giới hạn hiện tại

**Mục tiêu hướng tới `v1.0.0` (Bản ổn định chính thức):**
- Thu thập phản hồi thử nghiệm thực tế trên nhiều phiên bản Windows 10/11, các bản phân phối Linux, bút cảm ứng (Surface, Wacom, Huion, XP-Pen) và Wayland/X11.
- Phát hành thêm gói Linux `AppImage` / Flatpak dựng sẵn bên cạnh `.deb` và `.tar.gz`.
- Tinh chỉnh hoàn thiện trải nghiệm dựa trên báo cáo từ giai đoạn Public Beta `v0.9.x`.

**Phạm vi & giới hạn hiện tại:**
- Chỉ hỗ trợ **Windows 10/11 (`x64`)** và **Linux (`x64`)** (chưa hỗ trợ macOS, iPadOS, Android).
- Bộ cài Windows chưa có chữ ký số thương mại (có thể hiện cảnh báo `SmartScreen` ở lần chạy đầu; có thể đối chiếu mã `.sha256` đi kèm).
- Tính năng ghi âm trên Linux yêu cầu máy có sẵn công cụ PipeWire (`pw-record`/`pw-play`) hoặc PulseAudio (`parec`/`paplay`).

---

## Hỏi đáp thường gặp

**Swift note S có miễn phí không?**
Có. **Swift note S** miễn phí cho mục đích cá nhân, học tập, giảng dạy, nghiên cứu và các hoạt động phi thương mại theo giấy phép [PolyForm Noncommercial License 1.0.0](LICENSE).

**Ứng dụng có cần tạo tài khoản hay kết nối mạng không?**
Không. Ứng dụng hoạt động hoàn toàn ngoại tuyến và không thu thập dữ liệu người dùng. Nếu muốn đồng bộ giữa nhiều máy, bạn chỉ cần trỏ thư mục Vault trong **Cài đặt → Thư viện & Bảo mật** vào thư mục OneDrive, Google Drive hoặc Syncthing của bạn.

**Vì sao Windows Defender SmartScreen lại hiện cảnh báo khi mở bộ cài?**
Chứng chỉ ký số Authenticode yêu cầu chi phí duy trì hằng năm, nên các phần mềm mã nguồn mở độc lập thường chưa có chữ ký này và bị Windows đánh dấu là file mới chưa phổ biến. Bạn có thể xem trực tiếp mã nguồn, log build trên GitHub Actions hoặc kiểm tra mã `.sha256` trước khi bấm **More info → Run anyway**.

**Người khác có mở được bài ghi chú mình gửi không?**
- **Xuất PDF (`Ctrl+Shift+E`) hoặc In (`Ctrl+P`):** Mở được trên mọi trình đọc PDF ở Windows, macOS, Linux, iOS, Android với nét mực vector sắc nét.
- **File `.swnote`:** Mở và chỉnh sửa lại toàn bộ nét bút, hình khối, PDF nền và ghi âm trên **Swift note S** (cả Windows lẫn Linux).

**File cấu hình và bản nháp khôi phục nằm ở đâu?**
- **Windows:** `%APPDATA%\SwiftNoteS\settings.json` và `%LOCALAPPDATA%\SwiftNoteS\drafts\autosave.swnote`
- **Linux:** `~/.config/swiftnote/settings.json` và `~/.local/state/swiftnote/recovery_draft.swnote`

---

## Góp ý & Báo lỗi

Phản hồi trong giai đoạn thử nghiệm giúp **Swift note S** hoàn thiện nhanh hơn cho bản `v1.0.0`. Nếu gặp lỗi hiển thị, lỗi bút hoặc có ý tưởng cải tiến:

- Tạo báo lỗi mới tại [**GitHub Issues**](https://github.com/nguyennguyenplus-source/swiftnotes/issues).
- Vui lòng đính kèm **phiên bản hệ điều hành** (ví dụ: Windows 11 24H2 / Zorin OS 18), **loại bút/bảng vẽ** (nếu dùng), **các bước tái hiện lỗi** và ảnh chụp màn hình nếu có.
- Các vấn đề bảo mật xem tại [SECURITY.md](SECURITY.md). Lịch sử cập nhật chi tiết xem tại [CHANGELOG.md](CHANGELOG.md).

## Giấy phép

**Swift note S** được phát hành theo giấy phép [PolyForm Noncommercial License 1.0.0](LICENSE). Các phông chữ và biểu tượng mã nguồn mở đi kèm giữ nguyên giấy phép gốc tại [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

<div align="center">
<sub>Xây dựng bằng Rust &amp; C++20 · Direct2D 1.3 (Windows) · GTK4 GPU/Cairo (Linux) · Định dạng mở <code>.swnote</code></sub>
</div>
