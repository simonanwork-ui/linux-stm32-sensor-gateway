# Linux STM32 Sensor Gateway V1

Gateway C11 cho Linux. Nhận UART một chiều từ STM32, lưu CSV và phát NDJSON cho ứng dụng trên cùng máy.

## Chạy nhanh

Cần GCC, Make và glibc. Test cần Python 3, PTY và loopback. Không cần thư viện JSON hay socat.

```sh
git clone -b gateway-v1 https://github.com/simonanwork-ui/linux-stm32-sensor-gateway.git
cd linux-stm32-sensor-gateway
make clean all
./gateway < sample.v1
cat gateway.csv
# Demo liên tục trong terminal A
while true; do cat sample.v1; sleep 1; done | ./gateway - demo.csv 9000
# Terminal B và C, nếu đã cài netcat
nc 127.0.0.1 9000
```

Demo lặp lại cùng tick. Ctrl+C để dừng. Demo Day 06 vẫn chạy riêng bằng `./logger < samples.txt` và ghi đè data.csv theo schema hai cột cũ.

Cú pháp `./gateway [DEVICE|- [CSV [PORT]]]`. Mặc định stdin, gateway.csv và 9000. Dùng file CSV riêng cho mỗi tiến trình. Gateway nối thêm, kiểm tra header và LF cuối file. Mỗi mẫu được fflush trước khi phát, chưa đảm bảo bền vững khi mất điện. Lỗi ghi làm tiến trình thoát khác 0 và có thể mất các mẫu đang chờ.

## UART thật và checklist tại bàn thử

- [ ] Kiểm tra sơ đồ board và mức logic phù hợp. Nối USART1 TX của STM32 tới RX USB-UART TTL tương thích 3.3 V và GND chung. Để TX adapter rời. Không dùng RS-232 trực tiếp.
- [ ] Tìm thiết bị bằng `ls -l /dev/serial/by-id/`, kiểm tra quyền đọc (thường nhóm dialout) và đóng serial monitor khác.
- [ ] Chạy `./gateway /dev/ttyUSB0 bench.csv 9000` với đường dẫn thực, ưu tiên symlink by-id ổn định. Kiểm tra stderr báo serial connected. Raw 115200 8N1, không flow control.
- [ ] Mở hai nc, so tick và host_ms với `tail -f bench.csv` trong ít nhất một phút. Xác nhận log monitor không sinh mẫu.
- [ ] Thử lỗi từng cảm biến theo quy trình board. Kiểm tra flag, ô trống, null và dữ liệu hồi phục.
- [ ] Reset MCU, rút và cắm lại adapter, kiểm tra reconnect, Ctrl+C và chạy lại với cùng CSV. Ghi lại board, firmware SHA, adapter và log thực tế.

## Giao thức

Đối chiếu [Core/Src/main.c tại 5c55a68](https://github.com/simonanwork-ui/stm32-freertos-multisensor-monitor/blob/5c55a68da6be23152495b87cf5b78dce9decab66/Core/Src/main.c#L966-L978). Firmware dùng osDelay(1000), khoảng một mẫu/s. Ví dụ trước CRLF

```text
DATA:{"temp":32.0,"hum":60.0,"pitch":1.25,"roll":-2.00,"warn":0,"tick":1000,"reason":0,"dht11_data_ok":1,"mpu6050_data_ok":1}
```

- protocol.c chỉ nhận tập con JSON của V1. Đúng chín tên literal duy nhất, thứ tự tùy ý, không escape tên hay trường mở rộng. Bốn số đo dùng số JSON hữu hạn trong miền strtod. Các trường còn lại phải là số nguyên thập phân không dấu. Hai flag chỉ 0 hoặc 1.
- tick và warn là uint32, lần lượt là ms kể từ boot và bộ đếm cảnh báo tích lũy. reason là bitmask uint8, bit 0..4 tương ứng nhiệt độ cao, pitch cao/thấp, roll cao/thấp. Không có seq/CRC. Tick nhảy có thể do trễ, reset hoặc wrap (~49,7 ngày). Không suy ra số frame mất hay đảm bảo phát hiện mọi lỗi bit.
- DHT lỗi có thể giữ temp/hum cũ, MPU lỗi có thể đưa pitch/roll về 0. Frame vẫn hợp lệ. Cặp có flag 0 trở thành hai ô trống CSV và hai null NDJSON. Giữ cả hai flag. host_ms là Unix ms theo CLOCK_REALTIME tại lúc xử lý LF, có thể thay đổi khi chỉnh đồng hồ.
- Chấp nhận LF hoặc CRLF. Tối đa 512 byte trước LF gồm CR. NUL hoặc quá dài làm bỏ cả dòng tới LF. Dòng dở bỏ khi EOF/mất kết nối. Boot, WARNING, ERROR, monitor khoảng 5 s và dòng trống được đếm ignored. stderr báo trạng thái và tổng valid, ignored, malformed, dropped khi dừng. valid gồm cả mẫu bị bỏ do đầy queue.

## Luồng dữ liệu và ghi chú phỏng vấn

```text
main: poll -> read -> feed -> timestamp -> queue[64]
                                              |
writer:                                      pop -> CSV -> TCP clients
```

- Vì sao cần framer? Một read có thể chứa nửa dòng hoặc nhiều dòng. Giữ trạng thái giữa các read. Mở lại thiết bị sau 250 ms khi mất kết nối và xóa phần dòng cũ. Không tự mở lại chỉ vì MCU im lặng.
- Mutex bảo vệ head, count, closed và vùng mẫu. Writer chờ condvar trong vòng while để kiểm tra lại điều kiện sau khi thức. Không giữ mutex lúc I/O. Khi đầy, bỏ mẫu mới và đếm dropped. Đĩa chậm kéo dài vẫn có thể gây mất mẫu.
- Vì sao một consumer? Hai pop độc lập sẽ chia mẫu giữa hai đầu ra. Một writer ghi rồi phát cùng bản sao. Chỉ nhận kết nối khi có mẫu, tối đa 16 client, loopback IPv4, không xác thực hay replay. send không chặn, ngắt khi lỗi hoặc gửi thiếu. Client bỏ dòng thiếu LF cuối kết nối. TCP thành công chỉ có nghĩa kernel nhận byte.
- SIGINT/SIGTERM đặt cờ, poll chờ tối đa 200 ms khi đang kết nối. Main đóng queue, đánh thức writer, chờ hết mẫu bằng join rồi đóng tài nguyên. Thời gian dừng phụ thuộc I/O đĩa.

## Kiểm thử cloud

```sh
make clean test
make sanitize
# Nếu LeakSanitizer bị ptrace chặn như trên cloud
ASAN_OPTIONS=detect_leaks=0 make sanitize
make clean all
```

GCC 14.2.0, Python 3.12.16. Build thường và ASan + UBSan với detect_leaks=0 đều cho

```text
unit OK
stdin, CSV, PTY, TCP, reconnect, signals OK
```

unit.c kiểm tra framing, NUL, overflow, thứ tự FIFO, drain, CSV và client không đọc với buffer TCP nhỏ (2.000 dòng). integration.py chạy binary thật với stdin và PTY, dữ liệu sai kiểu, các chunk, CSV append, xung đột port, hai client, đổi PTY giữa frame, SIGINT và SIGTERM. Chưa xác minh rò rỉ bằng LeakSanitizer hoặc thử phần cứng. PTY không kiểm tra điện áp, sai baud hay driver USB thực.
