# ZaloLite

Phiên bản **Zalo Lite** gọn nhẹ chạy trên Windows 10/11, bao gồm cả **bản chạy trực tiếp** và **mã nguồn (source code)**.

## Cấu trúc thư mục

| Thành phần | Mô tả | Dung lượng / Công nghệ |
| :--- | :--- | :--- |
| `ZaloLite.exe` | Bản **Native C++** chạy trên nền tảng Microsoft Edge WebView2 có sẵn của Windows 10/11 (khuyên dùng, tối ưu RAM/CPU, tích hợp bộ lọc tối ưu và tính năng mở rộng ZBiz). | ~602 KB |
| `ZaloLite-Portable.exe` | Bản **Portable** độc lập, không cần cài đặt. | ~17.5 MB |
| `zalo-lite-native/` | Mã nguồn **C++ / WebView2** (`main.cpp`, `zbiz.js`, `resource.rc`, `include/`). | C++ / Win32 / WebView2 |
| `ctdozlite-0.0.1/` | Mã nguồn **Rust** (`ctdozlite`, sử dụng `eframe` / `reqwest` / `tokio`). | Rust |
| `app.ico` | Icon ứng dụng. | ~123 KB |
| `HuongDan_SuDung.txt` | Hướng dẫn sử dụng nhanh. | ~1 KB |

## Hướng dẫn sử dụng nhanh

1. Tải về hoặc clone repo này.
2. Nhấp đúp chuột vào **`ZaloLite.exe`** để mở và đăng nhập sử dụng ngay (hoặc dùng **`ZaloLite-Portable.exe`** nếu muốn chạy bản Portable độc lập).
3. Để đưa shortcut ra Desktop (Windows 11): Nhấp chuột phải vào `ZaloLite.exe` → **Show more options** → **Send to** → **Desktop (create shortcut)**.
