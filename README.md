# Linux Data Logger

## Chức năng

Chương trình C chạy trên Linux, đọc từng dòng dữ liệu mẫu
từ stdin, tách nhiệt độ và độ ẩm rồi ghi vào data.csv.

Dòng sai định dạng hoặc quá dài được thông báo và đếm lỗi.
Chương trình tiếp tục xử lý các dòng phía sau.

## Build và chạy

Biên dịch:
make

Đọc dữ liệu từ file:
./logger < samples.txt

Xem kết quả:
cat data.csv

## Ví dụ

Đầu vào:
DATA:{"temp":32.0,"hum":60.0}

Nội dung data.csv:
temp,hum
32.0,60.0

## Giới hạn

- Đang dùng dữ liệu mẫu từ file hoặc bàn phím.
- Chấp nhận định dạng cố định, trường temp đứng trước hum.
- Mỗi dòng tối đa 255 ký tự dữ liệu, chưa tính xuống dòng.
- Số được ghi vào CSV với một chữ số thập phân.
- Mỗi lần chạy, chế độ mở file "w" xóa nội dung CSV cũ.
