# Bàn giao phiên luxpower_sna (cập nhật 9/12/2026 11:05 giờ VN)

Mục tiêu: để ESP32 (ESPHome component `luxpower_sna`) đọc và điều khiển inverter Luxpower SNA 6K như app LuxCloud. Tài liệu gốc: `docs/luxcloud-app-vs-repo.md` (mục 11.x là nhật ký phân tích, 11.13 là bắt gói, 11.14 là dump hold).

## 0. ĐỌC TRƯỚC: trạng thái lúc chuyển phiên (9/12 11:05 giờ VN)

**homehna đang chạy V14c**, build trên PC (ESPHome 2026.4.3, thư mục `F:\Developers\LuxCloud\build3`), nạp OTA lúc **10:53**, file `F:\Developers\LuxCloud\deploy\homehna.v14c.ota.bin` md5 `ce1998b1461794ee07a9b70f03dd377b`. Chuỗi nạp trong ngày, mỗi lần đều được người dùng đồng ý riêng: V13 (09:51) → V14 (10:29) → V14b (10:44) → V14c (10:53). Đường lui: `homehna.v14b.ota.bin`, `homehna.v14.ota.bin`, `homehna.v13.ota.bin` cùng thư mục `deploy`.

**Người dùng yêu cầu theo dõi khoảng 1 giờ từ 10:53 (đến ~11:55) rồi mới quyết định bước tiếp. Đừng nạp hay commit gì trước khi hỏi.**

Số liệu lúc 11:05: heap trung bình 60,1 KB, thấp nhất 53,9 KB (ngay lúc boot), hiện ~60,6 KB, phẳng, không xu hướng giảm. Từ 10:53 không có cảnh báo `jk_modbus`/`luxpower_sna`, không có `SOC latch`/`EOC`/`BRAKE` (chưa gặp tình huống kích hoạt). Máy đang sạc 15–18 A, DCL 50 A, CCL 60 A, SOC báo 21, pin ~3,27 V/cell.

**Tiêu chí ổn sau 1 giờ:** (1) không reboot lạ (reset reason không đổi, uptime tăng liên tục); (2) heap không giảm đều, tối thiểu còn trên ~50 KB (`heap_guard` reboot nếu dưới 35 KB 3 lần liền); (3) không có `took a long time` của `jk_modbus`/`luxpower_sna` ngoài đợt MQTT lúc boot; (4) nếu có `SOC latch ON/OFF` thì không đổi liên tục (cách nhau ≥15 s), `EOC cleared (Ah)` chỉ sau xả thật.

**Lệnh kiểm tra** (SSH vào VM: ghim host key bằng `ssh-keyscan` rồi so vân tay với bản đã biết; file khóa và vân tay lưu ngoài repo, xem memory `ota-publish-vm`). Trên VM log nằm ở `/var/log/homehna-debug.log`:
- Heap: `sudo grep free_heap /var/log/homehna-debug.log | tail -40`
- Cảnh báo chậm: `sudo grep -E "took a long|luxpower_sna" /var/log/homehna-debug.log | tail`
- Điều khiển: `sudo grep -E "bms_ctl|latch|EOC|BRAKE" /var/log/homehna-debug.log | tail`
- Reset reason / uptime: `sudo grep -E "reset_reason|uptime" /var/log/homehna-debug.log | tail -4`
Log trên MQTT là tin retained nên dashboard hay hiện lại dòng WARN cũ khi kết nối, đừng nhầm là mới.

**Việc quyết định sau khi theo dõi (theo thứ tự đề xuất):**
1. **Làm V14 bền.** Hiện chỉ có bản nạp tay từ PC. `homehna.yaml` trên VM (`/opt/stack/esphome/config/homehna.yaml`, root, dùng sudo) và GitHub `main` vẫn là V13, nên nút Firmware Update hoặc build trên VM sẽ đưa máy về V13 và về `luxpower_sna` của `main`. Cách: commit + push (KHÔNG đưa vào `secrets.yaml`, `tools/*.py`, log, và thư mục con `esphome/showcase/.esphome/packages/8e5593db`), sao lưu `homehna.yaml` trên VM, đổi include sang `charge_discharge_controller_v14.yaml`, build trên VM (cùng toolchain với V13, lấy lại ~8 KB heap nền), scp về và nạp. Cần người dùng đồng ý từng bước.
2. **Công tắc `CAN Automatic Charge Current` đang OFF** (hoặc từng OFF): sạc chạy 60 A cố định, logic CCL/EOC của V14 không có tác dụng với chiều sạc. Hỏi người dùng rồi bật lại.
3. **V14 chưa làm** (đã phân tích, xếp theo giá trị): đọc `raw_state` + `on_raw_value` kèm timeout mất khung JK (hiện `.state` đi qua bộ lọc delta/heartbeat nên có thể cũ, và không bao giờ NaN khi JK chết, nên nhánh "BMS offline 60 s thì hạ về 5 A" không chạy); lọc CCL 30 s kèm bảo vệ 5 mV (đường cong CCL dốc ~2,4 A/mV); hysteresis ±1 A ở đầu ra; giữ EOC khi JK còn đang cân bằng; giới hạn dòng theo nhiệt độ; trần theo OCP×0,9 của JK.
4. **Cảnh báo còn lại:** MQTT lúc boot (132–406 ms, "Dropped 11 inbound MQTT events", do publish hàng trăm trạng thái + HA discovery, giảm bằng cách bớt entity). `jk_modbus` rải throttle 20..39 s đã làm (V14c), chờ xác nhận lâu dài.
5. Việc cũ: FC16 đặt giờ inverter (reg 12–14), thanh ghi Fan max speed/Grid CT/Grid Loss Warning Clear (mục 4), các entity ghi đang tắt.

**Thiết bị (người dùng nói 9/12):** homehna = Hà Nội, pin 280 Ah 16S, PV ~15 kW, thuộc tài khoản LuxCloud của người khác nên KHÔNG xem được từ tài khoản `paulsteigel` (chỉ thấy trạm Hà Nam và Hòa Bình). homehnm = Hà Nam, pin 100 Ah 15 cell, firmware gốc, cùng cơ chế sạc/xả cũ, hay "gần đầy thì dừng nhanh rồi tăng"; biểu đồ 8/12 của nó cho thấy sạc cắt về 0 và đảo chiều nhiều lần ở 08:30–12:00. Hòa Bình = axit chì 100 Ah, Lux tự quản, không BMS/CAN, dùng làm đường tham chiếu. Chi tiết: memory `device-sites-luxcloud`.

**Phát hiện chính của phiên (đã sửa trong V14):** SOC latch của V13 nhấp nháy mỗi giây khi sạc lúc pin thấp (head<15 mV mà `chg_hold_ms` vẫn ≥10 s); EOC bị xoá chỉ vì xả 2 A trong 1 tick; điện áp nghỉ chỉ bù lúc xả nên đổi chiều sạc→xả làm DCL rơi ~23 A. Mô phỏng: `F:\Developers\LuxCloud\analysis\sim_v14.py`. Tham khảo YamBMS (github.com/Sleeper85/esphome-yambms, GPLv3: học ý tưởng, không chép mã): dwell 10 s, hysteresis điện áp, lọc CCL 30 s, giữ EOC khi cân bằng.

**Công cụ mới:** `esphome compile homehna.yaml` trong `F:\Developers\LuxCloud\build3` (dùng `PLATFORMIO_CORE_DIR=F:\Developers\ESPHOME\pio-core`, `luxpower_sna` lấy từ working tree repo, `secrets.yaml` thật, **không bao giờ chia sẻ hay đưa vào repo**); nạp OTA: `esphome.espota2.run_ota('192.168.100.29', 8266, ota_password, Path(file))` (đọc mật khẩu từ `build3\secrets.yaml`, không in ra). Tab LuxCloud mà phiên này mở trong Chrome (nhóm tab riêng) có thể đóng.

## 1. Thiết bị và trạng thái hiện tại

| Thứ | Giá trị |
|---|---|
| Inverter | SNA 6K, SN 61430V1169, FW cBaa-33919A |
| Dongle | DG60706845, LAN 192.168.100.18 (dongle mới, không sửa được server trong app) |
| ESP "homehna" | **192.168.100.29** (không phải .10), OTA cổng **8266**. Từ 9/12 09:51 chạy bản **V13** (ĐÃ THAY bằng V14c lúc 10:53, xem mục 0) (md5 `27a462117ad1f322fafc4a18f1795950`, build trên VM từ `main` commit `1d6f142`). Bản gốc để quay lại: `F:\Developers\LuxCloud\restore\homehna.production.ota.bin` (md5 `51140d0e...`) |
| Router Draytek | 192.168.100.254. Mục DNS `dongle.luxpowertek.com` đã được xoá, dongle online lại bình thường |
| VM | myhome.sfdp.net: dashboard ESPHome, mosquitto (docker), `/opt/stack/ota/homehna/` đã trả về bản gốc |

Lưu ý còn lại sau lần bắt gói: server `sea` (47.81.11.236) đã gửi frame 0xC4 "set server = 120.79.53.27,4346" qua proxy của em và dongle đã nhận. Dongle có thể đang lưu IP thay vì tên miền. Hiện chưa thấy hậu quả (dongle online, app dùng được).

## 2. Việc đã xong, đã xác minh với app

- Hold 0–279 đọc thô từ ESP, đối chiếu với app: khớp (file thô: `F:\Developers\LuxCloud\analysis\hold_dump_20261208.txt`).
- 3 thanh ghi bị jadx giấu bằng hằng `CipherSuite.*`: 137 (spec load compensate), 144 (floating voltage), 186.
- Reg 0 = `0x1AC0`: Rule bit 0–4, power rating bit 5–7, battery type bit 8–9, lithium/lead-acid bit 10–14, v.v. (bảng MODEL_BIT ở mục 11.11).
- Max AC Input Power: thô 90 = 9,0 kW, đơn vị 0,1 kW. Đã sửa `hold_max_ac_input_power` scale 100.0 trong `sensor.py`.
- EPS 230 V / 50 Hz (reg 90/91) scale 1. Đồng hồ inverter reg 12–14: mỗi thanh ghi 2 byte (năm-2000, tháng | ngày, giờ | phút, giây).
- Giao thức dongle: TCP thuần (không TLS), frame `A1 1A | proto | len | 01 | tcp_fn | datalog SN[10] | data_len | data`. 0xC1 heartbeat, 0xC2 dữ liệu dịch, 0xC3/0xC4 đọc/ghi tham số dongle. Dongle đẩy hold 0–79 và input 0–380 khi kết nối.

## 3. Thay đổi trong repo (CHƯA commit; đã compile OK ở 9/12, xem mục 0 và 9)

Sửa: `.gitignore`, `components/luxpower_sna/{__init__.py, luxpower_sna.cpp, luxpower_sna.h, number.py, sensor.py, switch.py}`, `esphome/common/luxpower.yaml`.
Mới: `components/luxpower_sna/{battery_codes.py, binary_sensor.py, select.py}`, `docs/luxcloud-app-vs-repo.md`, `docs/mach-den-relay-am-tuong.md`, tài liệu này.
Bị ignore: `tools/lux_sniff.py` (proxy bắt gói thụ động, không inject).

Điểm đáng chú ý:
- Option hub `hold_dump: true` log hold thô (`HOLDDUMP`), lặp lại mỗi 5 phút, đọc cả khối 240–279. **Không bật trong yaml repo**, chỉ bật ở bản sandbox.
- Các entity ghi (select pin/pin loại ắc quy, switch, number) có sẵn nhưng **đang tắt** trong `luxpower.yaml` cho tới khi người dùng đồng ý thử trên inverter thật. Chưa từng ghi gì xuống inverter.
- Sensor mới (chưa bật trong yaml): `hold_floating_voltage`, `hold_spec_load_compensate`, `hold_rule`.
- File `luxpower_sna.cpp` dùng CRLF: khi sửa bằng script phải chuẩn hoá line ending, nếu không thay thế sẽ lỗi âm thầm.

## 4. Chưa giải được

Không có trong APK và không có trong hold 0–279:
1. Fan 1/2 max speed (app hiện 70 %) và Fan slope.
2. Grid CT Connection.
3. Grid Loss Warning Clear.

Khi người dùng bấm READ trong app (chế độ cloud), cloud **không** gửi frame nào xuống dongle, nên bắt gói chưa lộ ra. Reg 253 = 10, 254 = 30, 258 = 0x3B17 chưa giải thích được.

Hướng tiếp (xếp theo chi phí):
- Đọc thử các dải khác qua ESP: 600+, 1000+, 2032 (cần thêm bank đọc trong `luxpower_sna.cpp`, chỉ đọc, an toàn).
- Nhờ người dùng đổi một giá trị vô hại trong app (ví dụ Fan speed 70 → 71) khi ESP đang dump thay đổi (`HOLD CHANGED reg N`), rồi trả lại. Cách này trực diện nhất, cần người dùng đồng ý.
- Chuyển hướng theo IP: PC không tới được 120.79.53.27, nên cần máy Linux/WSL với iptables REDIRECT 4346 hoặc chuyển tiếp tại Draytek. Đừng làm lại bằng DNS (đã gây lỗi wildcard và dongle offline).

Chưa đọc trong app (người dùng phải mở trang): Generator Function, AC Coupling, Smart Load, Other Setting, các trang con AC Charge / AC First / Forced Discharge.

## 5. Việc nên làm đầu phiên mới

1. Hỏi người dùng muốn commit chưa; nếu có thì chạy compile repo (`homehna.yaml`) để chắc bản sau sửa scale vẫn build, rồi commit (không commit `secrets.yaml`, `tools/*.py`, log).
2. Đề xuất FC16 + đặt giờ inverter (reg 12–14) — người dùng từng được hỏi và chưa trả lời.
3. Chọn một hướng ở mục 4 để tìm thanh ghi Fan/Grid CT.

## 6. Công cụ và đường dẫn

- Sandbox build: `F:\Developers\LuxCloud\build` (dùng `PLATFORMIO_CORE_DIR=F:\Developers\ESPHOME\pio-core`, build đầy đủ ~7–10 phút). `secrets.yaml` ở đó đang chứa mật khẩu MQTT/OTA thật (bản mẫu là `.placeholder.bak`). **Không bao giờ nạp bản build có secrets mẫu**: ESP vào Wi-Fi nhưng MQTT login lỗi và offline.
- Bản gốc để khôi phục: `F:\Developers\LuxCloud\restore\homehna.production.ota.bin`; bản sao trên VM `~/ota-backup-homehna-20261208/`.
- Nạp OTA native từ PC: `esphome.espota2.run_ota(host, 3232, ota_password, file)`. Log ESP: topic MQTT `homehna/debug` (đọc bằng `docker exec mosquitto mosquitto_sub` trên VM). Nút Firmware Update dùng http://ota.sfdp.net/homehna/homehna.ota.bin.
- APK, jadx, bảng thanh ghi: `F:\Developers\LuxCloud\` (xem memory `luxcloud-apk-re`). pcap có token: không commit, không in.
- SSH vào VM: dấu vân tay host đã được người dùng xác nhận trước đó; dùng known_hosts tạm đã ghim.

## 7. Quy tắc đã thống nhất

- Không trỏ dongle về PC lần nữa nếu chưa hỏi. Không nạp gì thêm lên ESP đang chạy nếu chưa hỏi. Không bao giờ nạp dongle khi chưa backup esptool và kiểm espefuse.
- Trong app chỉ chụp/đọc, không bấm điều khiển; không tự thao tác điện thoại khi người dùng đang cầm. Danh sách plant của tài khoản dealer chứa khách khác: không chép tên/địa chỉ vào tài liệu hay memory.
- Người dùng nói tiếng Việt, gọi trợ lý là "cụ".

## 8. Phiên 9/12 (sáng–trưa): homehna khởi động lại, sạc/xả, JK, DDNS

### 8.1 Nguyên nhân homehna reboot 08:06
Reset reason `exception/panic` sau 22 phút MQTT đứt-nối (07:43:59), heap tụt 66k → 23k (mất 5–6 KB mỗi lần nối lại) rồi panic. Chỉ homehna bị, các máy cùng IP công cộng không. **Nguyên nhân đứt MQTT đầu tiên chưa biết.** Cách điều tra và dữ liệu: memory `esp-reboot-forensics-vm`. Trên VM có dịch vụ systemd `homehna-log` ghi `/var/log/homehna-debug.log` (debug + status + heap + wifi + reset_reason, quay vòng 8 MB). Log `homehna/debug` trên MQTT là tin retained, nên dashboard hiện lại dòng WARN cũ khi kết nối, đừng nhầm là lỗi mới.

### 8.2 Đã commit/push (main)
- `4ed8424`: `canbus_status`/`charging_status` chỉ publish khi đổi (làm tươi 5 phút) và `heap_guard` trong `logger.yaml` (heap < 35 KB liên tiếp 3 lần → `safe_reboot`). Khung CAN gửi inverter không đổi. Đo nhịp 0x305 của inverter: chu kỳ 12 s (6 gói cách 1,2 s rồi im 6 s), ngưỡng mất liên lạc trong code là 20 s.
- `1d6f142` (opt-in, chỉ homehna dùng): `charge_discharge_controller_v13.yaml`, `jk_bms_fast.yaml`, `jk_bms_cells_16_slow.yaml`, `text_sensors_fast.yaml`, component `components/ddns_async/` + `dyndns_async.yaml`; `canbus_luxpower.yaml` thêm substitution `can_ramp_down`/`can_ramp_up` (mặc định 15/25, homehna đặt 100); `dyndns.yaml` thêm log thời gian tag `DynDNS`.
- `homehna.yaml` của dashboard trên VM (`/opt/stack/esphome/config/homehna.yaml`, root-owned, dùng sudo) đã đổi sang các file mới. Bản trước: `homehna.yaml.bak-20261209`. **Quay lại bản cũ** = chép bản sao lưu về, build trên VM, nạp; hoặc nạp thẳng file `restore`.

### 8.3 Vì sao sạc/xả bị ngắt (phân tích, chưa thấy trực tiếp một lần ngắt)
- JK chỉ cập nhật mỗi 15 s, bộ điều khiển V12 lại lấy trung bình 5 mẫu (~75 s) nên không thể bắt kịp bước tải.
- JK tự cắt ở cell 3,19 V (trễ 3 s), UVP slider 3,17 V nằm dưới nên BMS cắt trước. DVL 50,8 V cũng thấp hơn UVP tổng của JK 51,04 V.
- SOC báo cho inverter là cờ điện áp: 21 nếu cell nhỏ nhất ≥ UVP+2×gap (20 mV), ngược lại 20 (inverter dừng xả ở 20%) → sụt áp tải làm chập chờn.
- Đổi chiều dòng (±0,5 A) reset trạng thái, giới hạn rơi về 5 A rồi ramp lại.
V13: tính DCL/CCL mỗi giây từ điện áp nghỉ ước lượng (cell + k×I), UVP/OVP hiệu dụng theo JK (+15/−20 mV), phanh khẩn gần UVP của BMS, SOC chốt có hysteresis 15/60 mV, hệ số k tự học (khởi đầu 0,8 mV/A). Mô phỏng Python cho kết quả tốt (không thay thế thử thật). Log WARN tag `bms_ctl` (mỗi 60 s một dòng tóm tắt, chốt SOC, brake, EOC, học k). Entity text "CCCV Phase" hiện `CHG/DIS/IDLE`, headroom `h=…mV`, `k=…e-2`.

### 8.4 Kết quả nạp thử V13 lúc 09:51 (OTA cổng 8266, rc 0)
Máy lên lại, online, reset reason "Reboot request from esphome.ota", heap ~70 KB ổn định, `Charge Allowed & Discharge Allowed`, DCL ban đầu 33–35 A (headroom 35 mV so với UVP hiệu dụng 3.205 mV, thấp hơn mức cũ vì UVP hiệu dụng cao hơn slider 3.170), CCL 60 A. **Chưa thấy một lần tải tăng đột ngột hay ngắt nào sau khi nạp**, nên hiệu quả chống ngắt chưa kiểm chứng.

### 8.5 Việc còn lại / cần theo dõi
1. Công tắc `CAN Automatic Charge Current` đang **OFF** (sạc chạy chế độ tay = 60 A cố định, không taper). Chưa biết ai tắt; `on_boot` có bật. Hỏi người dùng, bật lại nếu muốn V13 điều khiển chiều sạc.
2. jk_modbus vẫn còn cảnh báo chậm (90–114 ms) sau khi đọc 1 s; nghi ngờ do `publish` MQTT bị chờ khóa outbox khi RTT tới VM ~90 ms. Hướng tiếp: cho các cảm biến nhanh (`min/max cell`, `current`, `total_voltage`) thành `internal` và chỉ xuất bản bản sao đã throttle ra MQTT; hoặc tăng `delta` (dòng 1 A). Theo dõi bằng `/var/log/homehna-debug.log`.
3. DDNS: `ddns_async` chạy 10 phút/lần trong task riêng; log INFO không lên MQTT (logger WARN), lỗi mới hiện WARN. `homehna.freemyip.com` đang trỏ 118.71.173.171 đúng IP hiện tại.
4. Theo dõi `k` học được (log `bms_ctl: k -> …`) và số lần chốt SOC trong vài ngày; chỉnh `k` ban đầu hoặc hệ số 1,3 nếu DCL quá chặt/lỏng. UVP hiệu dụng cao hơn có nghĩa là dùng ít pin hơn một chút; muốn xả sâu hơn thì hạ UVP trên chính JK.
5. SOC của JK đang là 1% trong khi cell ~3,22–3,24 V (lệch hiệu chuẩn); sẽ tự về 100% khi sạc đầy.
6. Chưa commit: các thay đổi `luxpower_sna` (component, sensor mới, select/binary_sensor), tài liệu mới. Bản sandbox `F:\Developers\LuxClouduild2` dùng secrets mẫu, **không bao giờ nạp**; file nạp thật là `F:\Developers\LuxCloud\deploy\homehna.v13.ota.bin`.
7. Các việc cũ ở mục 4–5 (Fan/Grid CT, FC16 đặt giờ inverter) vẫn mở.

## 9. V14 (viết 9/12 buổi sáng, ĐÃ nạp homehna 10:29, CHƯA commit)

File: `esphome/common/bms/charge_discharge_controller_v14.yaml` (V13 vẫn nguyên làm đường lui; dùng V14 bằng cách thay dòng include trong `homehna.yaml` trên VM, chưa làm). Chỉ sửa ba thứ, các phần khác giữ như V13:

1. **SOC latch hết nhấp nháy.** V13: nhánh BẬT kiểm `head<15` trước, nhánh TẮT là `head>60 || chg_hold>=10 s` mà `chg_hold` không reset, nên khi sạc lúc pin thấp latch bật/tắt mỗi giây và SOC báo inverter đổi 20↔21. V14: bật sau `head<15 mV` liên tục 5 s, tắt khi `head>60` hoặc (sạc >3 A liên tục 10 s và `head>30`), mỗi lần đổi cách nhau ≥15 s.
2. **EOC không bị xoá bởi xả thoáng qua.** V13 xoá khi `cur<-2` trong 1 tick. V14 cộng dồn Ah xả ròng kể từ EOC (sạc trừ lại) và chỉ xoá khi ≥3% dung lượng (tối thiểu 1,5 Ah) hoặc điện áp nghỉ tụt >3 cửa sổ dưới `taper_start`. Chốt EOC chấp nhận dòng ≥ −0,5 A (trước đây đòi >0), nên pin đầy nghỉ ở 0 A vẫn được chốt.
3. **Điện áp nghỉ bù theo dòng có dấu** (`min − k·I`, `max − 0,7k·I`, I>0 là sạc). V13 chỉ bù lúc xả nên lúc sạc DCL báo cao hơn thật, đổi chiều sạc→xả làm DCL rơi vài chục A trong vài giây.

Kiểm tra: mô phỏng Python `F:\Developers\LuxCloud\analysis\sim_v14.py` (port logic, không phải mã thật): latch V13 112–142 lần đổi trạng thái trong 180 s so với 1 lần ở V14; EOC V13 xoá sau xả 3 A trong 5 s, V14 giữ, xoá sau ~36 phút xả 5 A với pin 100 Ah; DCL đổi chiều sạc→xả V13 rơi ~23 A trong 20 s, V14 phẳng. Compile thử ở `F:\Developers\LuxCloud\build3` (dùng secrets thật, **không nạp**).

Chưa làm (đã phân tích, theo thứ tự): đọc `raw_state` + `on_raw_value` kèm timeout mất khung JK (hiện `.state` đi qua bộ lọc delta/heartbeat nên dữ liệu có thể cũ và không bao giờ NaN khi JK chết); lọc CCL 30 s kèm bảo vệ 5 mV; hysteresis ±1 A ở đầu ra; giữ EOC khi JK còn đang cân bằng; giới hạn theo nhiệt độ.

Thiết bị: homehna = Hà Nội (tài khoản LuxCloud khác, pin 280 Ah), homehnm = Hà Nam (100 Ah, 15 cell, firmware gốc, đặc trưng "gần đầy thì dừng rồi tăng"), Hòa Bình = axit chì Lux tự quản. Xem memory `device-sites-luxcloud`.

**Trạng thái nạp (9/12 10:29 giờ VN):** build local `F:\Developers\LuxClouduild3` (ESPHome 2026.4.3 trên PC, secrets thật, `luxpower_sna` lấy từ working tree chưa commit), file nạp `F:\Developers\LuxCloud\deploy\homehna.v14.ota.bin` md5 `2ac36695e739375d5ae99cc969ea24f8`, OTA cổng 8266 rc 0. Máy lên lại online lúc 03:29 UTC, dòng `bms_ctl` mới cho thấy bù dòng có dấu đang chạy (sạc 12,7 A: Vmin 3249 → Vrest 3239). Reset reason lần này là `other watchdogs` (hai lần nạp V13 là `Reboot request from esphome.ota`), cần xem có lặp lại không. Đường lui: nạp `deploy\homehna.v13.ota.bin`.

**Lưu ý:** `homehna.yaml` trên VM và file trên GitHub main vẫn là V13, nên nút Firmware Update hoặc build trên VM sẽ đưa máy về V13 (và về `luxpower_sna` của main). Muốn V14 bền: commit + push các thay đổi, đổi include trong `/opt/stack/esphome/config/homehna.yaml` (sao lưu trước), build trên VM.

**V14b (9/12 ~10:36, đã compile, CHƯA nạp):** log sau khi nạp V14 báo `luxpower_sna took a long time (71 ms)`. Nguyên nhân: mỗi lần đọc hold xong, `notify_hold_listeners_()` publish lại TOÀN BỘ thực thể hold (switch, number, select, ~100 sensor) trong một lượt `loop()`, khoảng 100+ lần MQTT, và bị chặn khi task MQTT giữ khoá (RTT tới VM ~90 ms). Sửa trong component: (1) chỉ publish khi có thanh ghi hold đổi, hoặc làm tươi 10 phút/lần; (2) khi cần publish thì chia nhỏ, tối đa 12 thực thể hoặc 5 ms mỗi tick; (3) `loop()` xử lý gói theo ngân sách 8 ms mỗi tick, phần còn lại để lại trong `recv_buf_`; (4) `try_recv_()` không đọc quá chỗ trống của bộ đệm nên không mất dữ liệu. File: `F:\Developers\LuxCloud\deploy\homehna.v14b.ota.bin`. Cần cụ đồng ý trước khi nạp.

**V14b ĐÃ nạp 10:44** (md5 `97b3bd9e...`, reset reason lại là `Reboot request from esphome.ota`). 6+ phút đầu kể cả một vòng đọc hold: không còn cảnh báo `luxpower_sna took a long time`.

**V14c (10:51, đã compile, CHƯA nạp):** nguồn cảnh báo `jk_modbus took 110-172 ms` mỗi 30 s là 66 cảm biến JK (50 trong `jk_bms_fast.yaml` + 16 cell trong `jk_bms_cells_16_slow.yaml`) cùng `throttle: 15s` khởi động đồng bộ nên cùng publish MQTT trong một khung. V14c rải chu kỳ 20..39 s (tối đa 4 cảm biến cùng chu kỳ), file nạp `deploy\homehna.v14c.ota.bin` md5 `ce1998b1461794ee07a9b70f03dd377b`.

**Lưu ý toolchain:** các bản V14/V14b/V14c build trên PC bằng ESPHome 2026.4.3, còn V13 build trên VM. Heap trống nền thấp hơn ~7 KB (khoảng 61 KB so với 68,7 KB của V13) và ngưỡng cảnh báo chậm là 30 ms thay vì 50 ms (nên thấy nhiều cảnh báo hơn). Heap V14b đang giảm khoảng 150 B/phút trong 6 phút đầu, cần theo dõi xem có tạnh (V14 tạnh ở ~58,4 KB). `heap_guard` tự reboot dưới 35 KB. Muốn đồng nhất toolchain: commit + push rồi build trên VM.

**V14c ĐÃ nạp 10:53 (rc 0, reset reason `Reboot request from esphome.ota`).** 4,5 phút đầu: không còn cảnh báo `jk_modbus` hay `luxpower_sna`, chỉ còn cảnh báo MQTT lúc khởi động (132/208 ms, không tránh được). Heap tạnh ở khoảng 60–61,5 KB, không còn xu hướng giảm. Đường lui: `deploy\homehna.v14b.ota.bin`, `homehna.v14.ota.bin`, `homehna.v13.ota.bin`. Chưa commit.

