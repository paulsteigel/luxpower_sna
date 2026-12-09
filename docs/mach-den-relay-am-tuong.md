# Module điều khiển đèn âm tường (relay cơ) — thiết kế đề xuất

Mục tiêu: bật/tắt đèn trong nhà (chủ yếu đèn LED, 220 V / 50 Hz), đặt trong đế âm tường sau touch panel,
điều khiển cục bộ bằng chạm + từ xa qua ESPHome/Home Assistant. Ưu tiên: **an toàn, bền, ít sự cố**, không cần dimmer.

> Thiết kế này dựa trên project EasyEDA "Wall Wifi switch (4 ways)" và "SSR compact (BT136D & T1635)" của cụ
> (mục 0). Module relay được thiết kế để **cắm thay cho module SSR**, giữ nguyên bo MCU và touch panel.

---

## 0. Những gì có trong thiết kế hiện tại của cụ (đọc từ EasyEDA)

| Khối | Hiện trạng |
|---|---|
| **Bo MCU** | ESP8266-01S + **PCF8574** (I²C, 4 chân P4–P7 ra module tải, P0–P3 đọc 4 nút chạm, INT về ESP), AMS1117-3.3, nguồn AC-DC 5 V (nhãn JZ-53E13), 4 cặp cổng tải LOAD1–4 + HAC. Header ra module tải: 3 chân **3,3 V / GND / Px** |
| **Touch panel** | 7 module **TTP223** (đầu ra I/O đưa về P0–P3 qua đầu nối 6 chân), PCB riêng |
| **Module SSR** | MOC3063S (ZC) → 2 × 390 Ω → **T1635-600G**, snubber **39 Ω + 10 nF**, **MOV S10K275** qua tải; lái bằng PCF8574 theo kiểu **sink** (LED opto nối 3,3 V qua 220 Ω, chân P kéo xuống = bật). Có bản BT136D (4 A); các bản `_dead` là bản cũ không dùng nữa (không phải hỏng) |
| Ghi chú của cụ trong mạch | PCF8574 chỉ sink ~10–25 mA; 3,3 V + 220 Ω hoạt động tốt; chỉ có 2 chân DC (3,3 V + Px) |

Những điểm hay, nên giữ nguyên:
- Kiểu lái **sink + PNP BC807** đảm bảo **mặc định TẮT** khi reset/boot (PCF8574 reset về mức cao yếu ~100 µA, không đủ bật gì).
  Đây là lý do **không được dùng NPN lái trực tiếp bằng PCF** (sẽ bật tải lúc khởi động).
- Cấu trúc module cắm rời: hỏng/đổi công nghệ tải chỉ thay module, không đụng bo MCU.
- Logic chạm qua PCF8574 + INT: mọi thứ cục bộ trong ESP.

Điểm cần lưu ý trong bản SSR (đã giải thích ở mục 1): T1635 trong hộp kín (tản nhiệt bằng mảng đồng, ~12 mm),
dòng rò snubber 10 nF ≈ 0,7 mA (LED nhấp nháy nhẹ nếu tải rất nhỏ), tải LED nhỏ có thể không đủ dòng giữ.
Ngoài ra, **mains đang đi qua header 2,54 mm** (module SSR cắm vào bo MCU): khoảng cách giữa các chân chỉ 2,54 mm, dòng định mức
header ~3 A, tiếp xúc cắm rút bị nóng/ăn mòn theo thời gian. Đây là điểm yếu cố hữu của kiểu module cắm khi có điện lưới.

---

## 0a. Lỗi thực tế của bản SSR: thỉnh thoảng giữa đêm đèn tự sáng

Module SSR không hỏng, nhưng đèn thỉnh thoảng tự sáng giữa đêm khi lệnh là TẮT. Các nguyên nhân khả dĩ (từ thường gặp nhất):

1. **Dòng rò qua snubber làm đèn LED chớp.** Snubber 39 Ω + 10 nF rò ≈ 0,7 mA ở 230 V. Driver bóng LED nạp dần vào tụ lọc bằng dòng rò này;
   đến ngưỡng khởi động thì driver chớp sáng ngắn rồi lại tắt, lặp lại mỗi vài giây/phút. Ban ngày không để ý, ban đêm thấy. Đây là triệu chứng điển hình của
   "SSR + LED". Hiện tượng: **chớp ngắn lặp lại hoặc sáng mờ**.
2. **Triac/opto bị kích giả bởi xung trên lưới (dV/dt).** Tủ lạnh, máy nén điều hòa, bơm nước đóng ngắt giữa đêm gây xung nhọn trên lưới; MOC zero-cross hoặc cổng
   T1635 nhận xung này và dẫn một nửa chu kỳ, thậm chí chốt đến hết chu kỳ. Hiện tượng: **sáng đột ngột một thoáng, hoặc sáng hẳn đến khi hết nửa chu kỳ**.
3. **Điện áp lưới tăng ban đêm (ít tải)** làm dòng rò và dV/dt cao hơn, nên các hiện tượng trên rõ hơn về đêm.
4. **Phần mềm/reset**: ESP reset hoặc PCF8574 mất cấu hình (nhiễu I²C) làm chân P kéo xuống vài trăm ms. Kiểm tra log ESPHome (uptime, thời điểm reconnect) quanh giờ đèn sáng.

Cách phân biệt: nếu đèn **chớp rất ngắn rồi tắt** hoặc **sáng mờ** → nguyên nhân 1. Nếu **sáng hẳn một lúc** → xem log (nguyên nhân 4) hoặc xung lưới (nguyên nhân 2).

Relay cơ loại bỏ cả bốn: tiếp điểm hở nên **không có dòng rò**, xung lưới không thể đóng tiếp điểm, và cuộn chỉ có điện khi transistor dẫn;
`restore_mode: ALWAYS_OFF` và điện trở kéo xuống cho mặc định tắt. Đây là lý do mạnh để chọn relay cho đèn.

Nếu vẫn muốn sửa module SSR cũ: thử bỏ snubber 10 nF (nhưng triac dễ bị kích giả hơn); thêm tải giả/đối trọng song song bóng (tụ X2 100 nF + 100 Ω,
làm hao thêm điện); hoặc đổi sang MOC random-phase không zero-cross kèm trở gate–MT1 nhỏ để giảm kích giả. Mỗi cách đều chỉ giảm chứ không loại bỏ.

**Cập nhật sau khi cụ mô tả: đèn sáng hẳn, dù `on_boot` đã đặt TẮT.** Hiện tượng này loại bỏ gần hết nguyên nhân 1 (rò chớp)
và `on_boot` không giúp gì nếu ESP không reboot. Còn hai hướng:
- **Phần cứng (triac/opto):** T1635 bị kích bởi xung (hoặc không tự ngắt khi tải là driver LED có tụ lọc/phi tuyến) rồi **dẫn liên tục**,
  trong khi ESP vẫn nghĩ là TẮT. Hợp với việc "sáng hẳn, tự xảy ra ban đêm lúc tủ lạnh/điều hòa đóng ngắt".
- **I²C/PCF8574:** ESPHome chỉ ghi PCF8574 khi trạng thái đổi; nếu nhiễu làm thanh ghi PCF8574 lệch (hoặc chân bị kéo thấp), ESP vẫn hiển thị TẮT mãi.

**Kiểm tra rẻ nhất lần tới đèn tự sáng:** xem ngay Home Assistant/ESPHome hiện công tắc đó là **ON** hay **OFF**, và `uptime` có reset không.
Nếu HA báo **OFF** mà đèn sáng → lỗi tầng SSR/PCF8574 (đúng hướng bỏ chúng). Nếu HA báo **ON** → có lệnh bật thật (automation/HA/chạm giả), không phải lỗi mạch công suất.

Thiết kế mới (ESP-12F lái thẳng relay, không PCF8574) bỏ cả hai đường: không còn I²C ghi trạng thái, và tiếp điểm relay không thể bị xung lưới đóng.

---

## 0b. Quyết định hình thức (chốt sau khi biết hộp có đủ L, N và dây ra đèn)

Hộp âm tường đã có L, N và dây đến từng bóng (thay công tắc cơ): chỉ cần **1 L vào, 1 N vào, n dây L ra đèn** (n = số công tắc 1–4).

**MCU: dùng ESP-12F, không dùng ESP-01S.**

| | ESP-01S | ESP-12F |
|---|---|---|
| GPIO dùng được | 2 (GPIO0, GPIO2) → bắt buộc PCF8574 | 9 (4, 5, 12, 13, 14, 16, 15, 2, 0) → 4 relay + 4 chạm **không cần PCF8574** |
| Flash | 1 MB, ESPHome OTA rất chật | thường 4 MB (kiểm bằng `esptool flash_id`), OTA thoải mái |
| Kích thước | module 14×25 mm + đế cắm cao ~11 mm | 16×24 mm hàn thẳng (castellated), thấp hơn |
| Linh kiện thêm | PCF8574 + pull-up I²C + header | không |

ESP-01S giữ cho việc khác. Nếu sau này cần > 8 IO (nhiều đèn báo, 5 kênh) thì mới thêm PCF8574.

**Hình thức: 2 bo xếp chồng, relay hàn thẳng, KHÔNG làm module cắm từng kênh.**
```
 mặt kính ──[ BO TRƯỚC: ESP-12F + 4 TTP223 (hoặc pad cảm ứng) + đèn báo + AMS1117/LDO ]
                       │ cáp/đầu nối 6 chân SELV: +5V, GND, R1..R4 (4 tín hiệu relay) ... hoặc board-to-board
 trong hộp  ──[ BO SAU:  nguồn AC-DC 5V + 4 relay + MOV + cầu chì + khối đấu dây L/N/L1..L4 ]
```
- **Mains chỉ nằm ở bo sau**, đấu bằng khối đấu dây hàn thẳng (vít 5,0 mm hoặc lò xo), không qua header cắm. Bo trước chỉ có SELV 3,3/5 V,
  nên khi thay ESP/touch tay không phải đụng điện lưới.
- Ranh giới module nằm đúng ở đường SELV (5 V + 4 tín hiệu): đổi não (ESP-12F → ESP32 …) chỉ thay bo trước; bo sau là "dumb relay board" dùng lại được.
- Relay **hàn thẳng** (không làm đế cắm): tuổi thọ ~100 000 lần đóng, 20 lần/ngày ≈ 13 năm; đế cắm chỉ thêm điểm tiếp xúc kém và tăng chiều cao.
- Biến thể 2/3/4 kênh: làm 2 kích cỡ bo sau (2 relay và 4 relay), cùng bo trước (bỏ bớt chân chạm).
- **Kích thước lấy từ bo đã vừa đế của cụ** (đọc từ EasyEDA, không phải tôi tự đoán lòng đế Sino):
  - bo `Small_box`: **≈ 64 × 39 mm**, kèm một bo nguồn riêng `AC-DC module new` **≈ 30 × 22,5 mm**;
  - bo `Outlet_V2_50225_all_in` (4 ổ cắm, JZ-53E13 ≈ 21 × 27,5 mm): **≈ 79,9 × 49,5 mm** (bo lớn hơn, chưa chắc vừa hộp công tắc).
  Tôi lấy **64 × 39 mm làm khung giới hạn** cho mỗi bo (an toàn nhất), nếu cụ xác nhận hộp công tắc dùng khung lớn hơn thì nới ra.
- Bố trí trong khung 64 × 39 mm:
  - **Bo sau (mains)**: relay xếp **2 × 2** (≈ 38 × 31 mm, relay cỡ ~19 × 15,5 mm) ở nửa trái; **khối đấu dây 6 cực pitch 5,0 mm xếp dọc một cạnh 39 mm** (≈ 30 mm) ở nửa phải;
    MOV và cầu chì ở khe trống. Module nguồn **30 × 22,5 mm lắp trên bo riêng** (tận dụng `AC-DC module new`), xếp chồng bên trên vùng relay/đầu nối hoặc bắt trụ cạnh bo sau.
    Phần này chật; nếu relay lớn hơn 19 × 15,5 mm thì chuyển nguồn sang tầng riêng.
  - **Bo trước**: ESP-12F ở một đầu (ăng-ten ra mép), 4 TTP223 dàn theo chiều dài cho khớp 4 vùng chạm. Tổng độ dày chồng bo ~ 32–38 mm,
    cụ **kiểm lại chiều sâu lòng đế**.
- Kích thước thật của lòng đế Sino cụ chưa nhớ: tôi **không đoán**. Khi vẽ PCB sẽ lấy đúng outline `Small_box` làm viền bo (nhanh nhất, chắc vừa).
  Đặt ESP-12F ở **mép bo trước, ăng-ten hướng ra ngoài mép, không đặt đồng/linh kiện/dây mains ngay dưới ăng-ten** (khoảng trống ≥ 5–10 mm).
- Nguồn AC-DC: **dùng lại module JZ-53E13 hiện có (700 mA – 1 A, cụ đã xác nhận)**. Tải đỉnh: ESP-12F ~0,35 A + 4 cuộn × ~70 mA ≈ 0,63 A,
  nằm trong 700 mA, vẫn nên đóng relay lần lượt cách nhau ≥ 80 ms và thêm tụ 470 µF ở rail 5 V. Nếu chật chỗ có thể đổi HLK-PM01 (600 mA) chỉ khi dùng
  relay cuộn công suất thấp (~0,2 W, tổng cuộn ~0,16 A).

**Bản đồ chân ESP-12F gợi ý (4 relay + 4 chạm):**

| Chức năng | GPIO | Ghi chú |
|---|---|---|
| Relay 1–4 | **4, 5, 12, 13** | không phải chân strapping; NPN lái trực tiếp + kéo xuống 10 kΩ (tắt khi reset/boot) |
| Chạm 1 | 14 | TTP223 mức cao = chạm |
| Chạm 2 | 16 | `INPUT_PULLDOWN_16`, không có ngắt nên đọc theo chu kỳ |
| Chạm 3 | 2 | **TTP223 đặt jumper active-low** (nghỉ = cao, vì GPIO2 phải cao lúc boot); `inverted: true`; có đèn xanh trên module |
| Chạm 4 | 15 | nghỉ = thấp (đúng yêu cầu GPIO15 phải thấp lúc boot), thêm kéo xuống 10 kΩ ngoài; chạm = cao |
| GPIO0, EN, TX, RX | — | chỉ cho header nạp firmware (nút boot/flash), **không** nối TTP223 vào GPIO0 |

Mỗi relay thêm đèn LED + điện trở 1,5 kΩ song song cuộn → đèn báo **thật** (sáng khi relay đóng), không tốn GPIO.

---

## 0c. Chốt thiết kế (khung bo `Small_box` 64 × 39 mm đã được cụ xác nhận)

**Quyết định:** ESP-12F lái thẳng 4 relay 5 V (≥ 10 A, AgSnO2), 4 nút chạm TTP223, 2 bo + bo nguồn, không PCF8574, không SSR.

| Bo | Khung | Nội dung | Mains? |
|---|---|---|---|
| **Bo sau (relay)** | ≤ 64 × 39 mm | khối đấu dây 6 cực (L vào, N vào, OUT1–4), cầu chì F1 T1A, MOV 10D471K, 4 relay K1–K4, 4 × (NPN + 1 kΩ + 10 kΩ + diode + LED 1,5 kΩ), tụ 470 µF + 100 nF, đầu nối LINK | **có** |
| **Bo nguồn** | ≈ 30 × 22,5 mm (`AC-DC module new`) | JZ-53E13 (hoặc HLK-PM01), nối với bo sau bằng chân hàn/cắm 4 chân (AC-L, AC-N, +5 V, GND) | **có** (đầu AC) |
| **Bo trước (UI)** | ≤ 64 × 39 mm | ESP-12F, LDO 5 → 3,3 V (AMS1117-3.3 hoặc AP2112K-3.3 kèm tụ 10 µF + 100 nF), 4 TTP223, tụ đệm, header nạp (3V3, GND, TX, RX, GPIO0, EN), đầu nối LINK | không (SELV) |

**Đầu nối LINK (SELV, cụ giữ cho cả hai bo cùng chân):**

| Chân | Tín hiệu | Ghi chú |
|---|---|---|
| 1 | +5 V | từ bo nguồn qua bo sau |
| 2 | GND | |
| 3 | R1 | ← GPIO4 của ESP-12F |
| 4 | R2 | ← GPIO5 |
| 5 | R3 | ← GPIO12 |
| 6 | R4 | ← GPIO13 |

- Điện trở 1 kΩ (GPIO → B) và 10 kΩ kéo xuống đặt **trên bo sau**: nếu cáp LINK tuột, relay vẫn tắt.
- Nút chạm nằm trên bo trước, không qua LINK: TTP223 chạm 1 → GPIO14, 2 → GPIO16, 3 → GPIO2 (active-low), 4 → GPIO15.
- Cầu chì F1 chỉ nằm trên nhánh bo nguồn; đường tải L → COM relay đi thẳng, bảo vệ bằng MCB ở tủ điện.
- Chuỗi đóng relay lần lượt ≥ 80 ms; tụ 470 µF trên rail 5 V đặt tại bo sau, gần relay.

**Việc làm tiếp (chưa làm):** tạo bản sao trong EasyEDA (không sửa bản gốc): schematic bo sau, schematic bo trước, hai PCB theo viền `Small_box`.

---

## 0d. Bo cụ chỉ định làm nền: `Final_Main_140625` + `Final_touch_pannel_140625` (đọc từ EasyEDA)

Hai bo cùng khung **≈ 65 × 39 mm** (đo từ ruler EasyEDA), đúng ý tưởng "2 bo xếp chồng" ở mục 0b:
- **`Final_touch_pannel_140625`** (bo trước): 7 module TTP223 + đầu nối 6 chân (có chữ 3.3V, GND). **Giữ nguyên**.
- **`Final_Main_140625`** (bo sau): MS51FB9AE (TSSOP20), mạch phát hiện zero-cross (DB107 + 4N35 + transistor), 4 mạch lái NPN 2N3904 (`PWM1_out`…`PWM4_out`, mỗi cái 1 kΩ từ chân MCU),
  khối đấu dây 6 cực (3 khối × 2), cầu chì, đầu nối 7 chân ra touch panel, chỗ cho ESP (đế 2 × 4 chân kiểu ESP-01S) và 4 ổ cắm module công suất.
  Schematic `MCU` trong cùng project có ESP-12F (`SMDESP8266-12F`) nối MS51 qua UART + tín hiệu `ZCD`.

**Điều tôi thấy (ghi để tránh hiểu sai):**
1. **4 ổ cắm module công suất có bước rất hẹp ≈ 8,5 mm** (mỗi kênh 2 chân mains cách nhau ≈ 5,1 mm: chân tải, chân bus L; kèm khe cách ly phay trên PCB, và 2 chân tín hiệu).
   Vùng chứa 4 ổ cắm ≈ 29 × 15 mm. **Relay phổ thông (≥ 15 mm bề ngang) không cắm vừa các ổ cắm này.**
2. **Mạch lái NPN không thấy trở kéo xuống ở đế (chỉ 1 kΩ nối chân MCU).** Nếu MS51 khi reset/lập trình ICP ở chế độ quasi-bidirectional (mức cao yếu),
   cực đế có thể lên cao và **NPN dẫn → mạch ngoài bật** cho đến khi firmware cấu hình xong. Đây là **giả thuyết** chưa kiểm chứng (cần đo
   chân `PWMx` lúc reset và đối chiếu datasheet MS51), nhưng trùng với hiện tượng "đèn bật hẳn dù `on_boot` tắt" nếu MS51 từng reset (brownout/WDT) vào ban đêm.
   Với relay: thêm **trở kéo xuống 4,7–10 kΩ ở đế** và chọn chế độ chân MS51 (đẩy-kéo, khởi tạo mức thấp ngay đầu chương trình).
3. Các chân tín hiệu của ổ cắm hiện là **3,3 V (anốt LED opto) + sink `PWMx_out`**, **không có +5 V**. Cuộn relay 5 V phải có +5 V (không kéo từ 3,3 V được).
4. Bo đã có **zero-cross (ZCD)**: ESP/MS51 có thể **đóng relay đúng thời điểm gần điểm 0** (bù ~8–10 ms thời gian đóng cơ khí) để giảm dòng khởi động LED. Đây là lợi thế sẵn có.
5. Nguồn: `AC-DC module -new` ghi 25 mm trên bo (đoạn đo 25,000 mm); tôi chưa đọc được dòng thật của module này trong layout.

**Hai hướng sửa trên bo này (cần cụ chọn):**
- **A. Giữ nguyên bo, làm module relay mảnh cắm vào ổ cắm hiện tại.** Cần relay rộng ≤ ~6–7 mm (loại "slim" 6 A, ví dụ họ Finder 34.51; tôi chưa kiểm datasheet/hàng sẵn, và
  chân dài ~29 mm nên phải đặt nằm trên module, rất cao). Phải thêm +5 V vào ổ cắm (sửa PCB ít) + trở kéo xuống. **Dễ lắp lẫn SSR/relay nhưng cao và chật.**
- **B. Vẽ lại nửa phải bo `Final_Main` cho 4 relay hàn thẳng** (2 × 2 relay cỡ ~19 × 15,5 mm, hoặc 4 relay slim nằm ngang), bỏ 4 ổ cắm module; giữ nguyên MS51/ZCD/ESP/đầu nối touch/khối đấu dây/khung 65 × 39.
  Mạch lái giữ NPN + thêm diode hồi + trở kéo xuống + LED báo, **thêm +5 V**. **Khuyến nghị**, vì chặt chẽ hơn, thấp hơn, không có mains qua header cắm.

---

## 1. Kết luận chọn linh kiện đóng cắt

**Dùng relay cơ (AgSnO2, 16 A) cho đèn. Không dùng SSR triac T1635 + MOC làm phương án chính.**

| Tiêu chí | Relay cơ 16 A | SSR tự chế (T1635 + MOC3063) |
|---|---|---|
| Tản nhiệt trong hộp kín | ~0 W (chỉ cuộn 0,2–0,45 W) | ≈ 1,2 W / 1 A (Vt ≈ 1,2 V). TO-220 không tản nhiệt Rth ≈ 60 °C/W → **1 A đã tăng ~70 °C**, 2 A là cháy |
| Dòng rò khi tắt | 0 | Snubber RC rò: 47 nF = **3,4 mA**, 100 nF = **7,2 mA** → đèn LED **nhá/lập lòe/sáng mờ** khi tắt |
| Tải nhỏ (LED 3–10 W, ~15–45 mA) | Không vấn đề | Dòng giữ (IH) của triac ~ vài chục mA → tải nhỏ dễ **tự ngắt giữa chu kỳ, nhấp nháy** |
| Cách ly mains ↔ mạch chạm | Cuộn–tiếp điểm cách điện sẵn (chọn loại ≥ 4 kV) | Chỉ có opto MOC (~5 kV), cộng thêm khoảng cách PCB |
| Kiểu hỏng | Dính tiếp điểm (đèn không tắt) hoặc hở | Triac hỏng thường **đoản mạch → đèn sáng mãi** |
| Dòng khởi động LED (inrush) | Chịu tốt nếu tiếp điểm AgSnO2 + dư dòng | Triac chịu xung tốt (ITSM lớn) |
| Tiếng | Có tiếng "tách" | Im lặng |
| Giá, độ phức tạp | Rẻ, 4 linh kiện / kênh | MOC + triac + R + C + (tản nhiệt) |

Khi nào mới nên dùng SSR/triac: phòng ngủ cần **tuyệt đối im lặng**, tải thuần trở/đèn sợi đốt, hoặc cần dimmer
(khi đó dùng module dimmer riêng, đúng loại đèn). Với đèn LED on/off thì relay thắng ở mọi điểm trừ tiếng click.

Phương án "relay + triac song song" (hybrid, không hồ quang) và relay chốt (latching) chỉ đáng làm khi muốn tối ưu
thêm; xem mục 9.

### Chọn relay
- Họ linh kiện tham khảo: Hongfa HF115F / HF46F, Omron G5LE / G2RL, Panasonic ALQ. Rẻ: Songle SRD-05VDC-SL-C.
  Luôn đối chiếu datasheet, đừng tin nhãn.
- Tải thực tế của cụ: **1 bóng LED 30 W cho mỗi đường** (≈ 0,14 A, một driver nên dòng khởi động vừa phải): relay **≥ 10 A** là dư, chọn loại nhỏ nhất đạt yêu cầu dưới đây
  (16 A chỉ khi cần dư và có chỗ). Không cần NTC, không cần snubber.
- Cần: **≥ 10 A 250 VAC**, tiếp điểm **AgSnO2** (chống dính với tải LED/tụ), cách điện cuộn–tiếp điểm **≥ 4 kV**
  (Songle SRD thường chỉ 1500 VAC → chỉ dùng nếu mạch chạm hoàn toàn nằm sau nguồn cách ly và hộp kín tốt).
- Cuộn 5 V, công suất cuộn thấp (HF115F loại sensitive ~0,2 W) để giảm nóng và tải cho nguồn.
- Chiều cao ≤ 15–16 mm để lọt hộp âm tường.

---

## 2. Kiến trúc

```
                        ┌──────────── hộp âm tường (đế) ────────────────┐
 MCB 6–10 A (tủ điện)   │                                               │
 L ─────────────────────┼─►[F1 T1A]─┬──► HLK-PM01 (L) ─┐ 5 V cách ly    │
                        │           MOV1                │               │
 N ─────────────────────┼───────────┴──► HLK-PM01 (N)   │               │
                        │                               ▼               │
 L ──(nhánh tải, 0 cầu chì trên board)──► COM của K1..Kn   5 V ► ESP + relay + touch
                        │               NO của Kx ──────────────► ra đèn x (L đã đóng cắt)
 N ── Wago ─────────────┼──────────────────────────────────────────► N chung ra các đèn
                        └───────────────────────────────────────────────┘
```

- **Cần dây trung tính (N) trong hộp công tắc.** Nhà Việt Nam thường chỉ kéo dây pha qua công tắc, không có N.
  Nếu không có N: kéo thêm N (khuyến nghị), hoặc đặt module ở hộp nối trần/tủ điện và dùng nút nhấn
  bình thường ở tường. Không dùng kiểu "2 dây" với triac cho đèn LED.
- Đóng cắt **dây pha (L)**, không đóng cắt N. Dùng tiếp điểm **NO**: mất nguồn/chết MCU thì đèn tắt.
- Nhánh tải đi thẳng L → COM relay, được bảo vệ bởi MCB lighting ở tủ điện (6 A hoặc 10 A). Cầu chì F1 chỉ bảo vệ
  nhánh nguồn của mạch điều khiển, độc lập với tải.
- Nên có **RCBO 30 mA** cho mạch chiếu sáng ở tủ điện nếu chưa có.

---

## 3. Mạch từng phần

### 3.1 Nguồn (phía mains)
```
L ─[F1 T1A/250V chậm]─┬────────► PM01 AC/L
                      │
                    MOV1 10D471K (300 VAC)
                      │
N ────────────────────┴────────► PM01 AC/N
```
- **HLK-PM01 (5 V 3 W) cách ly**, hoặc HLK-5M05 (5 V 1 A) nếu nhiều kênh. Không dùng nguồn không cách ly
  (tụ hạ áp, buck LNK) khi có touch panel: tay người chạm tấm cảm ứng, mạch phải là SELV cách ly gia cường.
- Tính tải 5 V: ESP32-C3 đỉnh ~350 mA khi WiFi + cuộn relay (4 × ~70 mA = 280 mA) → **vượt 600 mA của PM01 nếu đóng
  cùng lúc**. Dùng 5M05 (1 A) hoặc cho các relay đóng **lần lượt cách nhau 50–100 ms** trong firmware,
  cộng tụ 470–1000 µF/10 V ở rail 5 V.
- MOV 275–300 VAC. Lưới nhà dân có thể lên 250 V+ nên chọn 300 VAC (10D471K). Đặt MOV **sau cầu chì**, sát
  cực vào nguồn, đường dây ngắn.

### 3.2 Mạch lái relay

**Với ESP-12F (mục 0b, khuyến nghị):** mỗi kênh chỉ cần `GPIO → R 1 kΩ → B của S8050/2N3904`, **R 10 kΩ từ B xuống GND**,
`E → GND`, `C → cuộn relay → +5 V`, diode 1N4148/1N4007 song song cuộn (katốt về +5 V), LED + 1,5 kΩ song song cuộn làm đèn báo.
GPIO 4/5/12/13 không phải chân strapping nên relay tắt khi reset/boot; điện trở kéo xuống chặn nhiễu.

**Với bo hiện tại (ESP-01S + PCF8574):** giữ kiểu sink — hai tầng transistor bên dưới.

#### Mạch lái cho PCF8574 (giữ kiểu sink của PCF8574)

Chân `P` (từ PCF8574) **kéo xuống = BẬT**, thả = TẮT (giống module SSR hiện tại). Hai tầng transistor:
tầng PNP chạy ở 3,3 V (như BC807 hiện tại), tầng NPN chạy cuộn 5 V.
```
 +3V3 ──┬──(E) Q1 BC807 PNP (B)──R1 3k3──── Px (PCF8574, sink)
        │          (C)
        │           │
        │          R2 1k
        │           ├───────────── B  Q2 S8050 / 2N3904 (NPN)
        │          R3 10k              (C)──┐
        │           │                       │
       GND         GND        +5V ──┬── K1 cuộn ──┘  D1 1N4148/1N4007 song song cuộn
                                    │               (katốt về +5V, anốt về colector Q2)
                                   C1 100 nF (sát cuộn)        (E) Q2 ── GND
```
- Px thả (mức cao yếu) → Q1 tắt → Q2 tắt → **relay tắt khi reset/boot/mất I²C**. Px kéo thấp (~0,4 V) → IB(Q1) ≈ 0,7 mA, IC(Q1) vài mA vào Q2,
  đủ cho cuộn 40–90 mA (hFE ≥ 100).
- **Cuộn relay lấy từ 5 V** nên header ra module phải thêm chân **+5 V**: `+5V / +3V3 / GND / Px` (đổi H7–H10 thành 1×4; module SSR cũ
  vẫn cắm được nếu không lắp chân thừa hoặc bỏ qua chân 5 V). Không cấp cuộn 3,3 V từ AMS1117: 4 cuộn ~0,3 A cộng ESP8266 làm AMS1117 nóng (~0,7 W) trong hộp kín.
- Kiểm tra nguồn 5 V AC-DC (JZ-53E13) đủ ≥ 600 mA: ESP8266-01S đỉnh ~300 mA + 4 cuộn. Nếu thiếu thì trong firmware **đóng lần lượt cách nhau ≥ 80 ms**.
- Firmware: `restore_mode: RESTORE_DEFAULT_OFF` / `ALWAYS_OFF` (cúp điện xong không bật cả nhà).
- Mỗi cuộn có diode hồi riêng đặt sát cuộn; điện trở kéo R3 10 kΩ để Q2 không nhận nhiễu.
- Phía mains của module: chân **COM** (từ HAC) và **NO** (ra LOADx), đặt đúng vị trí chân L / Load của module SSR cũ để thay thẳng.

### 3.3 Tiếp điểm và snubber
- **Đèn LED: KHÔNG gắn RC snubber qua tiếp điểm.** Tụ 0,1 µF qua tiếp điểm rò 7 mA khi tắt → đèn LED lập lòe, nhấp nháy,
  nhìn chung ngược mục đích. Với tải LED nhỏ (vài trăm mA), hồ quang tiếp điểm không đáng kể.
- Cần snubber **chỉ khi tải cảm** (quạt, chấn lưu sắt từ, motor, cuộn hút): RC qua tiếp điểm
  (hoặc MOV 275 V nhỏ qua tải) — xem 3.4.
- **Bảo vệ khỏi dòng khởi động LED (quan trọng hơn snubber):** mỗi bóng LED driver đóng mạch tại đỉnh sóng có thể
  hút xung 5–20 A trong ~100 µs; nhiều bóng song song + dây ngắn → hàng trăm A thoáng qua, làm **hàn dính tiếp điểm**.
  Giảm rủi ro bằng: relay 16 A AgSnO2, **≤ ~300 W LED mỗi kênh (≈ ≤ 20 bóng nhỏ)**, và nếu nhiều đèn hơn thì
  thêm NTC chống xung (ví dụ 5 Ω–10 Ω, dòng ≥ 3 A) nối tiếp tải, hoặc đóng ở zero-cross (mục 9).

### 3.4 Về tụ CBB22 và tụ cao áp cho snubber
Cụ hỏi nên dùng CBB22 loại bé hay tụ cao áp:
- **Tụ nào mắc song song trực tiếp qua lưới (L–N) hoặc qua tiếp điểm/triac phải là X2 (275 VAC, MKP, tự hồi phục,
  chống cháy).** CBB22 thông thường ghi 400 V/630 V **DC** và **không phải loại an toàn X**, không bắt buộc đạt
  tiêu chuẩn cháy/xung; hỏng có thể cháy trong hộp kín.
- Nếu dùng CBB22/CBB21 làm RC snubber thì: **≥ 630 VDC (loại 400 VDC không nên)**, **nối tiếp điện trở ≥ 47–100 Ω
  (1 W trở màng kim loại hoặc trở cắt chống cháy)**, tụ nhỏ **47 nF** cho tải LED/trở, **100 nF** cho tải cảm.
  Thử hiệu ứng: nên dùng tụ **X2 47–100 nF + 47–100 Ω** là chuẩn, đắt hơn vài ngàn đồng.
- Rò khi tắt: 47 nF ≈ 3,4 mA, 100 nF ≈ 7,2 mA ở 230 V. Đây là lý do relay LED không dùng snubber.
- Không dùng tụ cao áp gốm (cao áp "xanh") qua mains: nứt/hở là hỏng không báo trước, trừ loại Y/X có chứng nhận.

---

## 4. Phương án phụ: SSR triac (nếu vẫn muốn làm)

Chỉ cho tải ≤ ~1 A, thuần trở/LED có dòng giữ đủ. Mạch tham khảo (mỗi kênh):
```
5V ─R 200–270Ω─►MOC3063 pin1(A)   pin2(K)─►Q (NPN, lái từ GPIO như 3.2)
MOC3063 pin6 ─R2 330Ω 1/2W─► Gate T1635        MOC pin4 ─────────────► MT2
       (gate–MT1: R 1kΩ, tuỳ chọn chống nhiễu gate)
MT2 ◄── L vào         MT1 ──► ra đèn (L đã đóng cắt)
Snubber qua MT2–MT1: R 100Ω 1W + C X2 47 nF (chỉ khi tải cảm; LED bỏ)
```
- MOC: dùng loại **600 V**: MOC3063 (IFT 5 mA) hoặc MOC3061 (15 mA). Loại 400 V (MOC3021/3043) quá sát với đỉnh sóng
  325 V + dao động lưới + xung.
- MOC3041/42/43/61/62/63 là zero-cross, không điều pha; MOC3021/22/23/52 là random-phase. Đèn on/off dùng zero-cross.
- T1635 là **snubberless 16 A**, IGT tối đa 35 mA → dòng LED của MOC cần dư, mạch trên cấp ≥ 8–15 mA; đối chiếu
  datasheet T1635 (IGT, IH, tab). Tab TO-220 thường nối MT2 = mains → dùng bản **tab cách điện** hoặc cách điện cẩn thận.
- Vẫn phải xử lý: dòng rò khi tắt, tản nhiệt, dòng giữ với tải nhỏ. Vì vậy **chỉ làm phương án phụ**.

---

## 5. Bảo vệ và an toàn

1. **Cách ly mains ↔ phần chạm/MCU**: nguồn cách ly HLK + cuộn relay cách ly. Khoảng cách trên PCB mains ↔ SELV
   **≥ 6 mm creepage (tối thiểu 3 mm cho cách điện cơ bản)**, **phay khe ≥ 1 mm** dưới/giữa vùng mains và vùng 5 V.
2. **Bố trí PCB**: vùng mains ở một bên, vùng 5 V/MCU/chạm ở bên kia, relay nằm giữa (cuộn một phía, tiếp điểm một phía).
   Đường tải 1 oz Cu: **rộng ≥ 2 mm và phủ thiếc** (hoặc 2 oz) cho 2–5 A; đường L/N cho PM01 ≥ 0,8 mm.
3. **Không ai chạm vào mains**: tất cả đầu nối mains bọc nắp nhựa; dùng **đầu nối lò xo Wago** hoặc khối vít 300 V
   (siết kỹ, dây cốt 1,5 mm² Cadivi); đặt toàn board trong hộp nhựa chống cháy (**PC V0**); có thể bắt thêm vách ngăn nhựa
   giữa vùng mains và vùng chạm.
4. **Tấm chạm** (kính hoặc nhựa ≥ 3 mm) phải cách điện: điện cực cảm ứng nằm sau kính, nối đất 5 V (SELV) chứ
   không nối vào bất kỳ chân mains nào.
5. **Chống nhiễu cho MCU**: tụ 100 nF + 10 µF sát chân nguồn ESP, tụ 470–1000 µF ở rail 5 V, nối đất 5 V theo hình sao
   từ nguồn, relay tách khỏi dây ăng-ten; relay đóng cắt lần lượt (50–100 ms).
6. **Watchdog**: bật watchdog phần cứng/ESPHome, `reboot_timeout`; mất WiFi/HA thì **nút chạm vẫn điều khiển cục bộ**
   (logic chạm → relay nằm trong chính ESP, không phụ thuộc HA).
7. **Chống ẩm** (miền Bắc nồm): phủ conformal coat lên mạch 5 V/chạm (không phủ tiếp điểm relay, không phủ chân cắm),
   gói hạt hút ẩm, chống ngưng tụ sau kính; tăng debounce/thời gian giữ (≥ 50–100 ms) và hạ độ nhạy chạm.
8. **Quá nhiệt**: khoảng 1–2 W tổng trong hộp kín là đủ nóng; nên đo nhiệt vỏ sau 1–2 giờ đóng đủ tải. Cuộn công suất
   thấp + PM01 hiệu suất cao + không đặt sát nhau.
9. **Kiểm thử trước khi lắp**: đo cách điện mains ↔ SELV (megaohm 500 V DC, đạt > 100 MΩ), thử trên bàn với đèn sợi đốt/đèn LED
   thật qua ổ cắm có cầu chì, thử đóng/ngắt 10 000 lần, rút điện đột ngột, rồi mới đưa vào tường. Làm việc với 220 V:
   cắt MCB, thử bằng bút/đồng hồ, gắn nhãn; nếu không chắc về đấu nối ở tủ thì nhờ thợ điện.

---

## 6. BOM đề xuất (mỗi module relay cắm vào bo MCU hiện có; 4 module = 4 kênh)

Bo MCU giữ nguyên (ESP8266-01S + PCF8574 + AMS1117 + AC-DC 5 V); chỉ đổi header ra module thành 4 chân (+5 V, +3V3, GND, Px).
Bảng dưới là phần mới cho **mỗi module**, cộng linh kiện bảo vệ nguồn nếu bo MCU chưa có.

| Ref | Linh kiện | Ghi chú |
|---|---|---|
| (bo MCU) | ESP8266-01S, PCF8574, AMS1117-3.3 | có sẵn |
| PS1 | AC-DC 5 V hiện có, hoặc HLK-5M05 (5 V 1 A) nếu thiếu dòng | cách ly |
| F1 | Cầu chì chậm 1 A 250 V | chỉ nhánh nguồn |
| MOV1 | 10D471K | sau F1 |
| K1–K4 | Relay 5 V, 16 A, AgSnO2, cách điện ≥ 4 kV | HF115F-type / G5LE |
| Q1–Q4 | S8050 / 2N3904 | hoặc AO3400 |
| D1–D4 | 1N4148 / 1N4007 | diode hồi |
| R1 | 1 kΩ × 4 | gate/base |
| R2 | 10 kΩ × 4 | kéo xuống |
| C1 | 470–1000 µF/10 V | rail 5 V |
| C2 | 100 nF, 10 µF | decoupling ESP |
| J1 | Wago lò xo hoặc khối vít 300 V | cho L-in, N, các L-out |
| (tuỳ) | NTC 5–10 Ω, ≥ 3 A | chống xung đóng đèn LED nhiều |
| (tuỳ) | X2 47 nF + R 100 Ω 1 W | snubber chỉ khi tải cảm |

Chỉ để chọn nhanh: tải LED ≤ 300 W/kênh → relay 16 A AgSnO2, không snubber, không NTC; nhiều đèn hơn → thêm NTC
hoặc cách đóng zero-cross.

---

## 7. Giao diện chạm (giữ nguyên touch panel TTP223 hiện tại)

- Không cần sửa touch panel: 7 module TTP223 → đầu nối 6 chân → P0–P3 của PCF8574 như cũ. Relay không ảnh hưởng phần này.
- Logic cục bộ trong ESPHome: `binary_sensor` chạm (qua PCF8574) → `switch` relay; đồng bộ về HA qua API/MQTT.
- Chạm: chống rung 50–100 ms; nhấn giữ 1 s để "tắt cả nhà".
- **Relay gây xung nhiễu mạnh hơn SSR zero-cross**: khi tiếp điểm ngắt và cuộn nhả có thể làm TTP223 báo chạm giả và nhiễu I²C.
  Cách xử lý: tụ 100 nF + 10 µF sát TTP223/PCF8574, diode hồi sát cuộn, đường mains cách đường I²C/touch ≥ 6 mm,
  pull-up I²C 3,3 kΩ như hiện có (không tăng), và firmware **bỏ qua sự kiện chạm trong ~100 ms ngay sau khi đóng/ngắt relay**.
- Điện cực chạm cách đường mains ≥ 6 mm, dây điện cực ngắn, không chạy song song đường tải. Miền Bắc nồm: phủ lớp phủ chống ẩm cho mạch 3,3 V/chạm.

---

## 8a. Mẫu ESPHome cho ESP-12F (khuyến nghị, không PCF8574)

```yaml
esp8266:
  board: esp12e          # ESP-12F dùng cấu hình này

switch:
  - platform: gpio
    pin: GPIO4           # relay 1 (NPN lái trực tiếp, kéo xuống 10k)
    id: relay1
    name: "Đèn 1"
    restore_mode: ALWAYS_OFF
  - platform: gpio
    pin: GPIO5
    id: relay2
    name: "Đèn 2"
    restore_mode: ALWAYS_OFF
  - platform: gpio
    pin: GPIO12
    id: relay3
    name: "Đèn 3"
    restore_mode: ALWAYS_OFF
  - platform: gpio
    pin: GPIO13
    id: relay4
    name: "Đèn 4"
    restore_mode: ALWAYS_OFF

binary_sensor:
  - platform: gpio
    pin: { number: GPIO14, mode: INPUT }
    filters: [ delayed_on: 80ms ]
    on_press: [ { switch.toggle: relay1 } ]
  - platform: gpio
    pin: { number: GPIO16, mode: INPUT_PULLDOWN_16 }
    filters: [ delayed_on: 80ms ]
    on_press: [ { switch.toggle: relay2 } ]
  - platform: gpio
    pin: { number: GPIO2, mode: INPUT, inverted: true }   # TTP223 jumper active-low
    filters: [ delayed_on: 80ms ]
    on_press: [ { switch.toggle: relay3 } ]
  - platform: gpio
    pin: { number: GPIO15, mode: INPUT }
    filters: [ delayed_on: 80ms ]
    on_press: [ { switch.toggle: relay4 } ]
```
Giãn việc đóng nhiều relay cùng lúc (≥ 80 ms) bằng `delay` trong automation "bật tất cả".

---

## 8b. Mẫu ESPHome (giữ ESP-01S + PCF8574, nếu cụ vẫn dùng bo hiện có)

```yaml
i2c:
  sda: GPIO0
  scl: GPIO2
  frequency: 100kHz

pcf8574:
  - id: pcf_a
    address: 0x20      # đổi theo A0–A2 trên bo
    pcf8575: false

switch:
  - platform: gpio
    pin: { pcf8574: pcf_a, number: 4, mode: OUTPUT, inverted: true }   # P4: kéo thấp = bật relay
    id: relay1
    name: "Đèn phòng khách"
    restore_mode: RESTORE_DEFAULT_OFF
    on_turn_on:  [ { delay: 100ms } ]    # bỏ qua chạm giả ngay sau khi đóng (tuỳ chỉnh thêm cờ lọc)

binary_sensor:
  - platform: gpio
    pin: { pcf8574: pcf_a, number: 0, mode: INPUT, inverted: false }   # P0: TTP223 (mức cao = đang chạm)
    filters: [ delayed_on: 80ms ]
    on_press:
      - switch.toggle: relay1
```
(ESP8266-01S chỉ có GPIO0/GPIO2 cho I²C, đúng như bo hiện tại; GPIO0 là chân strapping nên đã có pull-up ngoài.
Đóng nhiều relay cùng lúc: dùng `interlock` hoặc `delay` giữa các lệnh để giãn ≥ 80 ms.)

---

## 9. Nâng cấp tuỳ chọn

- **Đóng ở zero-cross**: opto PC817 + 2 điện trở 100 kΩ/0,5 W lấy tín hiệu zero-cross, đóng relay trước ~8–10 ms để tiếp điểm
  chạm gần điểm 0 của sóng. Giảm đáng kể dòng khởi động LED và hồ quang, kéo dài tuổi thọ relay.
- **Relay chốt (latching)** 5 V: không tốn điện cuộn, không nóng, nhớ trạng thái khi mất điện; cần mạch lái 2 xung
  (cầu H hoặc 2 transistor + diode).
- **Hybrid relay + triac song song** (triac chỉ dẫn lúc đóng/ngắt vài chục ms): tiếp điểm không hồ quang, nhưng phức tạp,
  và đã nói ở trên, chỉ nên làm nếu cần tuổi thọ cực cao.
- **Đo năng lượng/nhiệt độ** (CSE7766/NTC) để cảnh báo quá tải.

---

## 10. Câu hỏi để chốt thiết kế

Đã xác nhận: hộp có đủ L, N và dây ra đèn; nguồn JZ-53E13 700 mA–1 A; đế chữ nhật chuẩn Sino; SSR cũ bị lỗi đèn tự sáng giữa đêm (mục 0a).

Còn cần biết:
1. (đã biết) Đèn sáng hẳn dù `on_boot` tắt; lần tới kiểm HA đang hiện ON hay OFF (mục 0a).
2. (đã biết) Mỗi đường 1 bóng LED 30 W.
3. Bo cũ nào nằm trong đế Sino của cụ: `Small_box` (64 × 39 mm) hay bo 80 × 50 mm? Mặc định tôi lấy `Small_box`.
   Nhãn mạch JZ-53E13 ghi **5 V / 3 W (≈ 600 mA)**, còn cụ nói 700 mA–1 A: nếu thực tế 600 mA thì giữ cuộn relay công suất thấp và đóng lần lượt.
4. Có chấp nhận tiếng "tách" của relay không? (Phòng ngủ rất yên có thể xét lại SSR, nhưng lỗi tự sáng ban đêm cho thấy SSR không hợp phòng ngủ.)
