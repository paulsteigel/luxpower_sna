# LuxCloud app (v5.0.1) so với component `luxpower_sna`

Tài liệu này so sánh những gì app **LuxCloud** (`com.lux.luxcloud` 5.0.1, versionCode 101, kéo từ điện thoại SM-A057F) đọc/ghi trên inverter với những gì component `luxpower_sna` và `esphome/common/luxpower.yaml` đã hỗ trợ. Ngày phân tích: 2026-12-08.

> Trạng thái kiểm tra: **chỉ kiểm trên PC** (đọc code app, ESPHome `config` + `compile` thành công). **Chưa nạp lên thiết bị thật, chưa đọc/ghi thanh ghi nào trên inverter thật.** Mọi mục đánh dấu "chưa kiểm" cần thử trên thiết bị trước khi tin.

## 1. Phương pháp và nguồn

- APK: `F:\Developers\LuxCloud\apk\luxcloud-base.apk` (sha256 `8d0fc3abe319126ae6431fad7d3a3d666cd7408a79d209c45a378d1c2ecf708b`). Giải nén vào `unpacked\base`, decompile Java bằng jadx vào `jadx-out`, resource vào `jadx-res`. Không chạy mã nào trong các thư mục đó.
- App là bản lai: phần giao diện chính là web (Vue, `assets/h5`) nói chuyện với **cloud** qua HTTP (`/WManage/web/maintain/remoteSet/*`, `remoteRead/read`). Cloud mới là nơi dịch tên tham số (`HOLD_*`, `FUNC_*`) sang số thanh ghi, nên **bảng input register không nằm trong app** (cloud trả JSON đã giải mã).
- Phần chạy **cục bộ** (nối thẳng dongle qua TCP 8000 hoặc Bluetooth) nằm trong Java và có bảng thanh ghi đầy đủ cho ghi: `LocalOffGridSetFragment` (họ SNA, đúng loại của cụ), `LocalSetFragment` (hybrid), `Local12KSetFragment`, `LocalMidSetFragment`, cùng enum `PARAM` (183 tham số có `getStartRegister()`).
- Bảng input register (0–239) dùng tài liệu giao thức đã có sẵn ở `tools/registermap.h` (V16 + RE app trước đó). App xác nhận **cách đọc hold**: `remoteRead` đọc hold theo khối 40 thanh ghi ở 0,40,80,120,160,200 (+240, +600 với một số model), hoặc khối 127 ở các model mới (0,127,240,254,337,600,1000,2032). Repo đọc hold 0–239 theo 6 khối 40, tức là giống app cho họ SNA. Riêng input, app chỉ đọc trực tiếp khối 240–279 (`LuxReadInput7Command`, lấy token PayGo).
- File dữ liệu thô đã bóc: `F:\Developers\LuxCloud\analysis\` (`param_enum.json`, `local_tables.json`, `local_startreg.json`).

## 2. Giao thức dongle (xác nhận từ app)

| Mục | Giá trị trong app | Repo |
|---|---|---|
| Frame TCP | prefix `A1 1A`, protocol 1 hoặc 2 | đã có |
| TCP function | 0xC1 heartbeat, 0xC2 translated data, 0xC3 đọc param dongle, 0xC4 ghi param dongle | có C1, C2; **chưa có C3/C4** |
| Device function | 3 đọc hold, 4 đọc input, 6 ghi 1 thanh ghi, **16 ghi nhiều thanh ghi**, 33/34/35 cập nhật firmware inverter | có 3, 4, 6; **chưa có 16** |
| Ghi nhiều (FC16) | `[0][16][serial 10B][start u16 LE][count u16 LE][byteCount][data][CRC16]` (app để serial inverter = 0 khi ghi nhiều) | chưa có |
| Đặt giờ inverter | `HOLD_TIME` = thanh ghi 12, ghi 3 thanh ghi bằng FC16, 6 byte lần lượt: `năm-2000, tháng, ngày, giờ, phút, giây` | chưa có |
| Param dongle (C3/C4) | index 1 = ghi serial datalog, index 3 = reset về mặc định (các index khác app dùng cho server/SSID) | chưa có |
| Reset inverter | ghi thanh ghi 11 (bit0 xóa năng lượng, bit1 khôi phục mặc định, bit7 khởi động lại) | có (restart, reset_all) |

Mã hoá giờ trong các cặp thanh ghi khung giờ: byte thấp = giờ, byte cao = phút (`phút*256 + giờ`), khớp với `LuxpowerSNATime` của repo.

## 3. Thanh ghi HOLD dùng trong màn hình SNA của app, so với repo

Cột "Repo trước" là trạng thái trước thay đổi này. Cột "Sau thay đổi" là những gì vừa thêm.

| Reg | Tên trong app (HOLD_*) | Repo trước | Sau thay đổi |
|---:|---|---|---|
| 11 | ALL_TO_DEFAULT | — | (như trước) |
| 12 | HOLD_TIME | — | (như trước) |
| 15 | HOLD_COM_ADDR | — | (như trước) |
| 20 | HOLD_PV_INPUT_MODE | — | sensor RO: hold_pv_input_mode (text); number/select (ghi, tắt): pv_input_mode (select) |
| 22 | HOLD_START_PV_VOLT | — | sensor RO: hold_pv_start_voltage |
| 25 | HOLD_GRID_VOLT_CONN_LOW | — | (như trước) |
| 26 | HOLD_GRID_VOLT_CONN_HIGH | — | (như trước) |
| 27 | HOLD_GRID_FREQ_CONN_LOW | — | (như trước) |
| 28 | HOLD_GRID_FREQ_CONN_HIGH | — | (như trước) |
| 29 | HOLD_GRID_VOLT_LIMIT1_LOW | — | (như trước) |
| 30 | HOLD_GRID_VOLT_LIMIT1_HIGH | — | (như trước) |
| 31 | HOLD_GRID_VOLT_LIMIT1_LOW_TIME | — | (như trước) |
| 32 | HOLD_GRID_VOLT_LIMIT1_HIGH_TIME | — | (như trước) |
| 33 | HOLD_GRID_VOLT_LIMIT2_LOW | — | (như trước) |
| 34 | HOLD_GRID_VOLT_LIMIT2_HIGH | — | (như trước) |
| 37 | HOLD_GRID_VOLT_LIMIT3_LOW | — | (như trước) |
| 38 | HOLD_GRID_VOLT_LIMIT3_HIGH | — | (như trước) |
| 41 | HOLD_GRID_VOLT_MOV_AVG_HIGH | — | (như trước) |
| 42 | HOLD_GRID_FREQ_LIMIT1_LOW | — | (như trước) |
| 43 | HOLD_GRID_FREQ_LIMIT1_HIGH | — | (như trước) |
| 46 | HOLD_GRID_FREQ_LIMIT2_LOW | — | (như trước) |
| 47 | HOLD_GRID_FREQ_LIMIT2_HIGH | — | (như trước) |
| 50 | HOLD_GRID_FREQ_LIMIT3_LOW | — | (như trước) |
| 51 | HOLD_GRID_FREQ_LIMIT3_HIGH | — | (như trước) |
| 64 | HOLD_CHARGE_POWER_PERCENT_CMD | number: charge_power_percent | (như trước) |
| 65 | HOLD_DISCHG_POWER_PERCENT_CMD | number: discharge_power_percent | (như trước) |
| 66 | HOLD_AC_CHARGE_POWER_CMD | number: ac_charge_power_percent | (như trước) |
| 67 | HOLD_AC_CHARGE_SOC_LIMIT | number: ac_charge_soc_limit | (như trước) |
| 68 | HOLD_AC_CHARGE_START_TIME | time platform (chưa dùng trong yaml) | text sensor RO hold_*_start/end_N |
| 69 | HOLD_AC_CHARGE_END_TIME | time platform (chưa dùng trong yaml) | text sensor RO hold_*_start/end_N |
| 70 | HOLD_AC_CHARGE_START_TIME_1 | time platform (chưa dùng trong yaml) | text sensor RO hold_*_start/end_N |
| 71 | HOLD_AC_CHARGE_END_TIME_1 | time platform (chưa dùng trong yaml) | text sensor RO hold_*_start/end_N |
| 72 | HOLD_AC_CHARGE_START_TIME_2 | time platform (chưa dùng trong yaml) | text sensor RO hold_*_start/end_N |
| 73 | HOLD_AC_CHARGE_END_TIME_2 | time platform (chưa dùng trong yaml) | text sensor RO hold_*_start/end_N |
| 74 | HOLD_FORCED_CHG_POWER_CMD | number: priority_charge_rate | (như trước) |
| 75 | HOLD_FORCED_CHG_SOC_LIMIT | number: priority_charge_soc | (như trước) |
| 76 | HOLD_FORCED_CHARGE_START_TIME | time platform (chưa dùng trong yaml) | text sensor RO hold_*_start/end_N |
| 77 | HOLD_FORCED_CHARGE_END_TIME | time platform (chưa dùng trong yaml) | text sensor RO hold_*_start/end_N |
| 78 | HOLD_FORCED_CHARGE_START_TIME_1 | time platform (chưa dùng trong yaml) | text sensor RO hold_*_start/end_N |
| 79 | HOLD_FORCED_CHARGE_END_TIME_1 | time platform (chưa dùng trong yaml) | text sensor RO hold_*_start/end_N |
| 80 | HOLD_FORCED_CHARGE_START_TIME_2 | time platform (chưa dùng trong yaml) | text sensor RO hold_*_start/end_N |
| 81 | HOLD_FORCED_CHARGE_END_TIME_2 | time platform (chưa dùng trong yaml) | text sensor RO hold_*_start/end_N |
| 82 | HOLD_FORCED_DISCHG_POWER_CMD | number: forced_discharge_power_percent | (như trước) |
| 83 | HOLD_FORCED_DISCHG_SOC_LIMIT | number: forced_discharge_soc_limit | (như trước) |
| 84 | HOLD_FORCED_DISCHARGE_START_TIME | time platform (chưa dùng trong yaml) | text sensor RO hold_*_start/end_N |
| 85 | HOLD_FORCED_DISCHARGE_END_TIME | time platform (chưa dùng trong yaml) | text sensor RO hold_*_start/end_N |
| 86 | HOLD_FORCED_DISCHARGE_START_TIME_1 | time platform (chưa dùng trong yaml) | text sensor RO hold_*_start/end_N |
| 87 | HOLD_FORCED_DISCHARGE_END_TIME_1 | time platform (chưa dùng trong yaml) | text sensor RO hold_*_start/end_N |
| 88 | HOLD_FORCED_DISCHARGE_START_TIME_2 | time platform (chưa dùng trong yaml) | text sensor RO hold_*_start/end_N |
| 89 | HOLD_FORCED_DISCHARGE_END_TIME_2 | time platform (chưa dùng trong yaml) | text sensor RO hold_*_start/end_N |
| 90 | HOLD_EPS_VOLT_SET | — | sensor RO: hold_eps_voltage_set |
| 91 | HOLD_EPS_FREQ_SET | — | sensor RO: hold_eps_frequency_set |
| 99 | HOLD_LEAD_ACID_CHARGE_VOLT_REF | number: charge_voltage | (như trước) |
| 100 | HOLD_LEAD_ACID_DISCHARGE_CUT_OFF_VOLT | number: discharge_cutoff_voltage | (như trước) |
| 101 | HOLD_LEAD_ACID_CHARGE_RATE | number: charge_current_limit | (như trước) |
| 102 | HOLD_LEAD_ACID_DISCHARGE_RATE | number: discharge_current_limit | (như trước) |
| 103 | HOLD_FEED_IN_GRID_POWER_PERCENT | number: feed_in_grid_power_percent | (như trước) |
| 105 | HOLD_DISCHG_CUT_OFF_SOC_EOD | number: discharge_cutoff_soc | (như trước) |
| 112 | HOLD_SET_MASTER_OR_SLAVE | — | (như trước) |
| 113 | HOLD_SET_COMPOSED_PHASE | — | (như trước) |
| 125 | HOLD_SOC_LOW_LIMIT_EPS_DISCHG | number: offgrid_discharge_cutoff_soc | (như trước) |
| 126 | HOLD_OPTIMAL_CHG_DISCHG_TIME | — | (như trước) |
| 137 | HOLD_SPEC_LOAD_COMPENSATE (jadx giấu thành `CipherSuite`, xem 11.11) | — | sensor RO (chưa bật): hold_spec_load_compensate |
| 144 | HOLD_FLOATING_VOLTAGE (jadx giấu thành `CipherSuite`, xem 11.11) | — | sensor RO (chưa bật): hold_floating_voltage |
| 145 | HOLD_OUTPUT_CONFIGURATION | — | sensor RO: hold_output_configuration |
| 146 | HOLD_LINE_MODE_INPUT | — | sensor RO: hold_line_mode_input |
| 147 | HOLD_BATTERY_CAPACITY | — | sensor RO: hold_battery_capacity |
| 148 | HOLD_NOMINAL_BATTERY_VOLTAGE | — | sensor RO: hold_battery_nominal_voltage |
| 149 | HOLD_EQUALIZATION_VOLTAGE | — | sensor RO: hold_equalization_voltage; number/select (ghi, tắt): equalization_voltage |
| 150 | HOLD_EQUALIZATION_PERIOD | — | sensor RO: hold_equalization_period; number/select (ghi, tắt): equalization_period |
| 151 | HOLD_EQUALIZATION_TIME | — | sensor RO: hold_equalization_time; number/select (ghi, tắt): equalization_time |
| 152 | HOLD_AC_FIRST_START_TIME | time platform (chưa dùng trong yaml) | text sensor RO hold_*_start/end_N |
| 153 | HOLD_AC_FIRST_END_TIME | time platform (chưa dùng trong yaml) | text sensor RO hold_*_start/end_N |
| 154 | HOLD_AC_FIRST_START_TIME_1 | time platform (chưa dùng trong yaml) | text sensor RO hold_*_start/end_N |
| 155 | HOLD_AC_FIRST_END_TIME_1 | time platform (chưa dùng trong yaml) | text sensor RO hold_*_start/end_N |
| 156 | HOLD_AC_FIRST_START_TIME_2 | time platform (chưa dùng trong yaml) | text sensor RO hold_*_start/end_N |
| 157 | HOLD_AC_FIRST_END_TIME_2 | time platform (chưa dùng trong yaml) | text sensor RO hold_*_start/end_N |
| 158 | HOLD_AC_CHARGE_START_BATTERY_VOLTAGE | number: ac_charge_start_voltage | (như trước) |
| 159 | HOLD_AC_CHARGE_END_BATTERY_VOLTAGE | number: ac_charge_end_voltage | (như trước) |
| 160 | HOLD_AC_CHARGE_START_BATTERY_SOC | number: ac_charge_start_soc | (như trước) |
| 161 | HOLD_AC_CHARGE_END_BATTERY_SOC | number: ac_charge_end_soc | (như trước) |
| 162 | HOLD_BATTERY_WARNING_VOLTAGE | number: battery_warning_voltage | (như trước) |
| 163 | HOLD_BATTERY_WARNING_RECOVERY_VOLTAGE | number: battery_warning_recovery_volt | (như trước) |
| 164 | HOLD_BATTERY_WARNING_SOC | number: battery_warning_soc | (như trước) |
| 165 | HOLD_BATTERY_WARNING_RECOVERY_SOC | number: battery_warning_recovery_soc | (như trước) |
| 166 | HOLD_BATTERY_LOW_TO_UTILITY_VOLTAGE | — | sensor RO: hold_battery_low_to_utility_voltage; number/select (ghi, tắt): battery_low_to_utility_voltage |
| 167 | HOLD_BATTERY_LOW_TO_UTILITY_SOC | — | sensor RO: hold_battery_low_to_utility_soc; number/select (ghi, tắt): battery_low_to_utility_soc |
| 168 | HOLD_AC_CHARGE_BATTERY_CURRENT | number: ac_charge_battery_current | (như trước) |
| 169 | HOLD_ON_GRID_EOD_VOLTAGE | number: ongrid_eod_voltage | (như trước) |
| 177 | HOLD_MAX_GENERATOR_INPUT_POWER | — | sensor RO: hold_max_generator_input_power; number/select (ghi, tắt): max_generator_input_power |

Ghi chú: `HOLD_*_TIME` trong app là 1 thanh ghi chứa cả giờ lẫn phút (app tách `_HOUR/_MINUTE` khi hiển thị). Một số tên (ví dụ `HOLD_LEAD_ACID_TEMPR_*` 106–109, `HOLD_MAINTENANCE_COUNT` 122) có trong enum cloud `PARAM` nhưng không được màn hình SNA cục bộ dùng, nên nằm ở bảng bên dưới hoặc chưa liệt kê.

### Thanh ghi HOLD chỉ có ở họ khác (12K, hybrid, MidBox, parallel...) — chưa cần cho SNA

| Reg | Tên trong app |
|---:|---|
| 23 | HOLD_CONNECT_TIME |
| 24 | HOLD_RECONNECT_TIME |
| 35 | HOLD_GRID_VOLT_LIMIT2_LOW_TIME |
| 36 | HOLD_GRID_VOLT_LIMIT2_HIGH_TIME |
| 39 | HOLD_GRID_VOLT_LIMIT3_LOW_TIME |
| 40 | HOLD_GRID_VOLT_LIMIT3_HIGH_TIME |
| 44 | HOLD_GRID_FREQ_LIMIT1_LOW_TIME |
| 45 | HOLD_GRID_FREQ_LIMIT1_HIGH_TIME |
| 48 | HOLD_GRID_FREQ_LIMIT2_LOW_TIME |
| 49 | HOLD_GRID_FREQ_LIMIT2_HIGH_TIME |
| 52 | HOLD_GRID_FREQ_LIMIT3_LOW_TIME |
| 53 | HOLD_GRID_FREQ_LIMIT3_HIGH_TIME |
| 54 | HOLD_MAX_Q_PERCENT_FOR_QV |
| 55 | HOLD_V1L |
| 56 | HOLD_V2L |
| 57 | HOLD_V1H |
| 58 | HOLD_V2H |
| 59 | HOLD_REACTIVE_POWER_CMD_TYPE |
| 60 | HOLD_ACTIVE_POWER_PERCENT_CMD |
| 61 | HOLD_REACTIVE_POWER_PERCENT_CMD |
| 62 | HOLD_PF_CMD |
| 63 | HOLD_POWER_SOFT_START_SLOPE |
| 96 | HOLD_DELAY_TIME_FOR_QV_CURVE |
| 97 | HOLD_DELAY_TIME_FOR_OVER_F_DERATE |
| 106 | HOLD_LEAD_ACID_TEMPR_LOWER_LIMIT_DISCHG |
| 107 | HOLD_LEAD_ACID_TEMPR_UPPER_LIMIT_DISCHG |
| 108 | HOLD_LEAD_ACID_TEMPR_LOWER_LIMIT_CHG |
| 109 | HOLD_LEAD_ACID_TEMPR_UPPER_LIMIT_CHG |
| 115 | _12K_HOLD_OVF_DERATE_START_POINT |
| 116 | HOLD_P_TO_USER_START_DISCHG |
| 118 | HOLD_VBAT_START_DERATING |
| 119 | HOLD_CT_POWER_OFFSET |
| 122 | HOLD_MAINTENANCE_COUNT |
| 134 | HOLD_UVF_DERATE_START_POINT |
| 136 | HOLD_OVF_DROOP_KOF |
| 176 | HOLD_MAX_AC_INPUT_POWER |
| 181 | HOLD_VOLT_WATT_V1 |
| 182 | HOLD_VOLT_WATT_V2 |
| 183 | HOLD_VOLT_WATT_DELAY_TIME |
| 184 | HOLD_VOLT_WATT_P2 |
| 185 | HOLD_VREF |
| 187 | HOLD_Q3 |
| 188 | HOLD_Q4 |
| 189 | HOLD_P1 |
| 190 | HOLD_P2 |
| 191 | HOLD_P3 |
| 193 | HOLD_UVF_DROOP_KUF |
| 186 | HOLD_VREF_ADJUSTMENT_TIME_CONSTANT (giải từ `CipherSuite`, xem 11.11) |
| 198 | OFF_GRID_HOLD_MAX_GEN_CHG_BAT_CURR |
| 201 | _12K_HOLD_CHARGE_FIRST_VOLT |
| 202 | _12K_HOLD_STOP_DISCHG_VOLT |
| 203 | _12K_HOLD_GRID_REGULATION |
| 204 | _12K_HOLD_LEAD_CAPACITY |
| 205 | _12K_HOLD_GRID_TYPE |
| 206 | _12K_HOLD_GRID_PEAK_SHAVING_POWER |
| 207 | _12K_HOLD_GRID_PEAK_SHAVING_SOC |
| 208 | _12K_HOLD_GRID_PEAK_SHAVING_VOLT |
| 213 | _12K_HOLD_SMART_LOAD_START_VOLT |
| 214 | _12K_HOLD_SMART_LOAD_END_VOLT |
| 215 | _12K_HOLD_SMART_LOAD_START_SOC |
| 216 | _12K_HOLD_SMART_LOAD_END_SOC |
| 217 | _12K_HOLD_START_PV_POWER |
| 218 | _12K_HOLD_GRID_PEAK_SHAVING_SOC_2 |
| 219 | _12K_HOLD_GRID_PEAK_SHAVING_VOLT_2 |
| 220 | _12K_HOLD_AC_COUPLE_START_SOC |
| 221 | _12K_HOLD_AC_COUPLE_END_SOC |
| 222 | _12K_HOLD_AC_COUPLE_START_VOLT |
| 223 | _12K_HOLD_AC_COUPLE_END_VOLT |
| 225 | HOLD_CUSTOM_PASSWORD |
| 2101 | BIT_PARALLEL_SETTINGS_ROLE |

## 4. Bit điều khiển (FUNC_* / BIT_*) xác nhận từ app (họ SNA)

| Thanh ghi | Bit | Tên trong app | Repo trước | Sau thay đổi |
|---:|---:|---|---|---|
| 21 | 0 | FUNC_EPS_EN | switch `power_backup_enable` | + binary_sensor `flag_eps_enable` |
| 21 | 7 | FUNC_AC_CHARGE | switch `ac_charge_enable` | + `flag_ac_charge` |
| 21 | 9 | FUNC_SET_TO_STANDBY | switch `normal_or_standby` | + `flag_standby` |
| 21 | 10 | FUNC_FORCED_DISCHG_EN | switch `forced_discharge_enable` | + `flag_forced_discharge` |
| 21 | 11 | FUNC_FORCED_CHG_EN | switch `charge_priority` | + `flag_forced_charge` |
| 21 | 15 | FUNC_FEED_IN_GRID_EN | switch `feed_in_grid` | + `flag_feed_in_grid` |
| 110 | 0 | FUNC_PV_GRID_OFF_EN | — | switch `pv_grid_off` (tắt), `flag_pv_grid_off` |
| 110 | 1 | FUNC_RUN_WITHOUT_GRID | — | switch `run_without_grid` (tắt), `flag_run_without_grid` |
| 110 | 2 | FUNC_MICRO_GRID_EN | — | switch `micro_grid` (tắt), `flag_micro_grid` |
| 110 | 3 | FUNC_BAT_SHARED | — | switch `battery_shared` (tắt), `flag_battery_shared` |
| 110 | 4 | (CHARGE_LAST, từ repo; app SNA không có bit này) | switch `charge_last` | `flag_charge_last` |
| 110 | 7 | FUNC_BUZZER_EN | — | switch `buzzer_enable` (tắt), `flag_buzzer` |
| 110 | 10 | FUNC_TAKE_LOAD_TOGETHER | switch `take_load_together` | `flag_take_load_together` |
| 110 | 14 | FUNC_GREEN_EN | — | switch `green_mode` (tắt), `flag_green_mode` |
| 110 | 11 (1 bit) | BIT_WORKING_MODE: 0 = Self Consumption, 1 = Charge First | — | select `work_mode` (tắt), text `hold_work_mode` |
| 120 | 1–3 (3 bit) | BIT_AC_CHARGE_TYPE: 0 Disable, 1 Time, 2 Battery Voltage, 3 Battery SOC, 4 Voltage+Time, 5 SOC+Time | — | select `ac_charge_type` (tắt), text `hold_ac_charge_type` |
| 120 | 4–5 (2 bit) | BIT_DISCHG_CONTROL_TYPE: 0 Voltage, 1 SOC (app SNA chỉ cho 0/1; chuỗi có thêm 2 = SOC+Voltage) | — | select `discharge_control_type` (tắt), text |
| 120 | 6 (1 bit) | BIT_ON_GRID_EOD_TYPE: 0 Voltage, 1 SOC | — | select `on_grid_eod_type` (tắt), text |
| 20 | toàn bộ | HOLD_PV_INPUT_MODE: 0 No PV, 1 PV1, 2 PV2, 3 PV1+PV2 cùng chuỗi, 4 khác chuỗi | — | select `pv_input_mode` (tắt), text |

Các bit khác của thanh ghi 21 trong repo (OVF derate, DRMS, anti-island, neutral detect, grid-on SS, seamless EPS, GFCI, DCI) có sẵn từ trước và tên `FUNC_*` tương ứng đều có trong app. Chưa xác nhận vị trí bit nào bằng app vì app họ SNA không thao tác chúng.

Thanh ghi 0 (`HOLD_MODEL`): app đọc theo trường bit của số 32 bit (thanh ghi 0 thấp, 1 cao): loại pin bit 8–9, loại lithium bit 10–14, loại meter bit 20, hãng meter bit 17–18, đo lường bit 16, bản US bit 19, công suất bit 5–7. Đã thêm `hold_model_low/high` dạng thô (chưa giải mã).

## 5. Input register (đọc)

App không giải mã input ở máy (trừ khối 240 của PayGo); cloud trả JSON. So với `Bank0..Bank4` (0–199) của repo thì phần đã khai thác khá đầy đủ. Còn trống (có trong `tools/registermap.h`, chưa có trong repo): 77 (kiểu đầu vào AC), 80/85–95 (trạng thái BMS), 99–100 (lỗi/cảnh báo BMS), 105, 113–114 (master/slave, tải on-grid), 120 (nửa bus), 153 (AC couple), 174 (switch state), 176–178 (lý do ngoại lệ, cờ cấm sạc/xả), 180–187 (3 pha), 200–239 (quick charge, smart load...). Chưa thêm vì vị trí chính xác trên SNA chưa kiểm bằng dữ liệu thật; cần đọc thử khối 160 và 200 trên con của cụ trước khi khai báo. Việc đọc thêm khối 200 còn tăng thời gian poll mỗi vòng.

## 6. Tính năng MỚI tìm được và thứ tự ưu tiên

| # | Tính năng | Loại | Trạng thái | Rủi ro |
|---|---|---|---|---|
| 1 | Hiển thị cấu hình hiện tại: work mode, kiểu AC charge, kiểu xả, kiểu EOD, PV input mode, các khung giờ AC charge / forced charge / forced discharge, dung lượng và điện áp danh định pin, công suất AC tối đa, cờ buzzer/green mode | đọc | **ĐÃ THÊM** (sensor, text_sensor, binary_sensor chỉ đọc) | không ghi gì |
| 2 | Đặt giờ inverter (FC16, thanh ghi 12–14) | ghi | chưa làm (cần thêm FC16 vào hàng đợi ghi) | thấp nhưng phải ghi đúng định dạng; giờ lệch làm các khung giờ lệch |
| 3 | Select: work mode / AC charge type / discharge control / EOD type / PV input mode | ghi | **ĐÃ THÊM, TẮT trong yaml** | trung bình: đổi cách inverter dùng lưới/pin |
| 4 | Công tắc thanh ghi 110: buzzer, green mode, battery shared, micro grid, run without grid, PV grid off | ghi | **ĐÃ THÊM, TẮT** | `run_without_grid`, `micro_grid`, `pv_grid_off` ảnh hưởng chế độ nối lưới, cao hơn buzzer/green |
| 5 | Number: max AC input power (176), max generator input power (177), max gen charge current (198), bat-low-to-utility V/SOC (166/167), equalization V/ngày/giờ (149–151) | ghi | **ĐÃ THÊM, TẮT** | trung bình; equalization nên để nguyên |
| 6 | Khung giờ ghi được (nền tảng `time` có sẵn, thanh ghi 68–89, 152–157) | ghi | có sẵn, chưa đưa vào yaml | thấp nếu giờ inverter đúng |
| 7 | Giới hạn bảo vệ lưới (25–53), thông số EPS 90/91, output config 145, line mode 146 | ghi | chỉ đọc (90, 91, 145, 146); 25–53 chưa đụng | **cao**, thuộc an toàn lưới, không nên ghi từ ESP |
| 8 | Param dongle (C3/C4): server, serial datalog | ghi dongle | chưa làm | liên quan ý định biến dongle thành proxy, xem mục 8 |
| 9 | Input mở rộng (BMS 85–95, 99–100, 176–178, 200+) | đọc | chưa làm | không ghi; cần kiểm vị trí bằng dữ liệu thật |

Các mục ghi (3, 4, 5) đều: đọc-sửa-ghi trên đúng các bit cần đổi, và **từ chối ghi nếu thanh ghi chưa được đọc từ inverter** (tránh ghi đè cả thanh ghi bằng 0). Cùng guard này được thêm cho các switch đã có từ trước.

## 7. Thay đổi trong repo

- `luxpower_sna.h/.cpp`: lớp `LuxpowerSNASelect`, các binding đọc-hold (`add_hold_sensor/text/time/flag`), cờ `hold_seen_` và `hold_ready(reg)`, guard ghi cho switch.
- `sensor.py`: thêm `hold_*` số, `hold_*` enum, `hold_{ac_charge,forced_charge,forced_discharge,ac_first}_{start,end}_{1..3}`.
- Mới: `binary_sensor.py` (14 cờ), `select.py` (5 select). `switch.py` +6, `number.py` +8, `__init__.py` AUTO_LOAD thêm `binary_sensor`, `select`.
- `esphome/common/luxpower.yaml`: bật 16 sensor chỉ đọc + 3 cờ chỉ đọc; các mục ghi nằm trong comment.
- `luxpower_package.yaml` (bản cũ ở gốc repo, đã lệch khỏi `esphome/common/luxpower.yaml`) **không** sửa.

## 8. Ý định biến dongle thành proxy trong suốt

Từ app: dongle nói với cloud bằng chính khung `A1 1A` + `0xC2` mà app/ESP dùng cục bộ, nên một proxy chuyển tiếp nguyên khung vẫn để LuxCloud điều khiển được mọi thứ (kể cả FC16 và cập nhật firmware inverter 33–35) mà không cần hiểu từng thanh ghi. Repo đã có `esp32_dongle/` (lux_cloud.c, lux_relay.c, lux_local_server.c, lux_mqtt.c) và `tools/lux_proxy.py`. Cần kiểm trước khi nạp đè: flash encryption/secure boot (`espefuse summary`), backup toàn bộ flash bằng `esptool read_flash` qua UART, giữ nguyên serial dongle và địa chỉ/cổng server.

## 9. Cái gì đã / chưa kiểm

| Hạng mục | Trạng thái |
|---|---|
| Đọc code app, vị trí thanh ghi/bit SNA | đã đọc từ code; **chưa đối chiếu với thiết bị thật** |
| `esphome config` + `esphome compile` cho `homehna.yaml` với component local | xem kết quả build bên dưới |
| Giá trị hiển thị của các sensor mới trên inverter 61430V1169 | **chưa kiểm** (cần nạp firmware, chưa làm vì homehna đang điều khiển sạc/xả) |
| Scale của thanh ghi 90/91 (EPS V/Hz), 145/146 | **chưa kiểm**, để dạng thô |
| Các mục ghi | **chưa ghi thanh ghi nào**; tắt trong yaml |
| Đặt giờ FC16 | chưa cài |

## 10. Kết quả build

- `esphome config homehna.yaml` và `esphome compile homehna.yaml` (ESPHome 2026.4.3, ESP32-S2, component lấy từ thư mục local, các gói còn lại từ `esphome/common`): **thành công**. RAM tĩnh 64800 B (19,8%), flash 1046362 B (57,0%), so với 62800 B / 1041754 B của bản dựng trước đó (+2,0 KB RAM, +4,6 KB flash).
- Bản biên dịch thử có **bật toàn bộ** entity mới (kể cả select, switch, number ghi được, 24 khung giờ, 14 cờ): **cũng biên dịch thành công** (`homehnaall`, RAM 72872 B = 22,2%, flash 1060010 B = 57,8%). Đây là mức tối đa nếu bật hết; yaml mặc định chỉ bật 16 sensor + 3 cờ chỉ đọc.
- Lần build đầu lỗi vì `select(...)` của POSIX bị trùng tên với namespace `esphome::select`; đã sửa thành `::select(...)`.
- Thư mục build: `F:\Developers\LuxCloud\build` (ngoài repo). Chưa nạp firmware nào lên thiết bị.


## 11. Bổ sung (2026-12-08, vòng 2): giao diện lấy từ đâu, loại pin/hãng pin, proxy

> Vẫn chỉ đọc code app. Chưa ghi gì lên inverter. Phần "người dùng đã thử" là lời cụ kể, em chưa thấy dữ liệu.

### 11.1 Giao diện app có tải từ server không? — Không

- Cả hai chế độ (cloud lẫn local) đều dùng giao diện **đóng sẵn trong APK**: `assets/h5` (đăng nhập/đăng ký), `assets/module/*` (cài đặt chế độ cloud), `assets/localSettings/*` (cài đặt chế độ local của MidBox). WebView nạp bằng `file:///android_asset/...`.
- Màn cài đặt local của họ SNA (`LocalOffGridSetFragment`) là **Java native**, danh sách tham số cứng trong code. Trang web `localSettings` chỉ dùng cho `LocalMidSetFragment`.
- Việc "tham số nào hiện, min/max, chỉ-đọc" do app tự tính trong enum `PARAM` (`checkInvisible(userData)`, `checkReadOnly(userData, inverter)`, `getPlatformSpecificData`) theo loại thiết bị, bản firmware và vai trò tài khoản. Server chỉ làm hai việc: dịch `HOLD_*`/`FUNC_*` sang thanh ghi ở chế độ cloud, và giải mã input register.
- Hệ quả: chế độ local đã lộ gần hết những gì app điều khiển được. Không có "layout ẩn trên server" để moi. Thứ còn khai thác thêm được là (a) các tham số local mà bảng trước chưa liệt kê, (b) min/max trong `PARAM` để làm giới hạn an toàn cho entity.

### 11.2 Loại pin và hãng pin (MODEL_BIT_*), thanh ghi 0

Đây là mục bảng trước mới chỉ đọc thô (`hold_model_low/high`). App ghi như sau (`LocalMidSetFragment`, nhánh `BIT_MODEL_PARAM`; ở cloud là `runBitModelRemoteWrite`):

1. Đọc 2 thanh ghi hold từ 0 (HOLD_MODEL, 32 bit, thanh ghi 0 là nửa thấp).
2. Thay đúng trường bit, giữ nguyên các bit còn lại.
3. Ghi lại bằng `writeSingle(0, ...)` (FC6 vào thanh ghi 0), rồi kiểm tra phản hồi lặp lại đúng địa chỉ.

| Trường | Bit (thanh ghi 0) | Giá trị |
|---|---|---|
| MODEL_BIT_BATTERY_TYPE | 8–9 | 0 Không pin, 1 Chì-axit, 2 Lithium |
| MODEL_BIT_LITHIUM_TYPE (hãng pin, khi loại = 2) | 10–14 | xem bảng dưới |
| MODEL_BIT_LEAD_ACID_TYPE (dung lượng, khi loại = 1) | 10–14 (cùng trường) | n → (n+1)×50 Ah, n = 0..31 (50 Ah đến 1600 Ah) |

Mã hãng pin lithium (lấy từ `batterySetting.html`; mã 0 lấy từ chú thích trong file, chưa đối chiếu danh sách chính thức):

| Mã | Hãng |
|---:|---|
| 0 | Standard / Zetara / Pytes / EG4 / BSL / Stackrack / Ampace / BigBattery |
| 1 | HINAESS |
| 2 | Pylon / UZ Energy / Shoto / Hubble / FreedomWon / BlueNova / Greenrich / VOLTA |
| 5 | GSL Energy |
| 6 | Luxpower / Meritsun / LBSA / HANCHU |
| 8 | Dyness |
| 14 | Green Battery |
| 18 | Fortress |
| 19 | Sunwoda / Renogy |
| 20 | Aobo |
| 21 | Weco |
| 3, 4, 7, 9–13, 15–17 | Dự phòng ("Rsvd") |

Lưu ý khi làm entity: thanh ghi 0 còn chứa công suất định mức (bit 5–7), loại meter, hãng meter, bản US... Sai một bit có thể đổi "danh tính" model. Phải đọc-sửa-ghi trên đúng trường bit, từ chối ghi khi chưa đọc được thanh ghi 0, và để tắt mặc định. Trang cài pin trong app còn có `FUNC_BAT_CHARGE_CONTROL`, `FUNC_BAT_DISCHARGE_CONTROL`, `FUNC_SNA_BAT_DISCHARGE_CONTROL` (chọn Volt/SOC) mà repo chưa có.

### 11.3 Thanh ghi bị bóc sót (đã giải xong ở 11.11)

jadx thay một số hằng số nguyên nhỏ bằng tên hằng `CipherSuite.*` (vì trùng giá trị), nên script bóc trước ghi `reg=None`. Đã giải được: `HOLD_FLOATING_VOLTAGE` = `TLS_DHE_PSK_WITH_AES_128_CBC_SHA` = 0x90 = **thanh ghi 144**. Màn SNA local ghi tham số này, mà bảng mục 3 chưa có. Nhiều tham số khác trong `param_enum.json` cũng có `reg: null` (ví dụ `HOLD_SYSTEM_CHARGE_SOC_LIMIT`, `HOLD_SPEC_LOAD_COMPENSATE`, `FUNC_BAT_CHARGE_CONTROL`); cần bóc lại có tính các hằng `CipherSuite.*` trước khi kết luận chúng "không có".

### 11.4 Proxy dongle và mã điều khiển từ server

Ý của cụ đúng: một proxy trong suốt thấy được khung cloud gửi xuống. Cách dùng: bấm một cài đặt trên web/app ở chế độ cloud, đọc khung `A1 1A` + `0xC2` ở proxy, suy ra thanh ghi và giá trị thật. Cách này lấp đúng chỗ app không có (input register do cloud giải mã, tên tham số cloud dùng nhưng app local không có).

Rủi ro cần kiểm trước, vì APK cho thấy **dongle đời mới nói TLS 1.2 PSK ở cổng local 8000**:

- `TcpManager.initialize` thử TLS trước, chờ 5 giây, thất bại mới rơi về TCP thô.
- Cipher suite 170 (0xAA, `TLS_DHE_PSK_WITH_AES_128_GCM_SHA256`), PSK identity `Client_identity`, khoá PSK = 16 byte đầu của `HMAC-SHA256(key="LuxPowerTek!", msg=<serial datalog 10 ký tự>)`.
- Repo hiện nối TCP thô nên dongle của cụ đang chấp nhận thô. Nếu dongle được cập nhật firmware và bắt buộc PSK-TLS, ESP sẽ mất kết nối. Đáng thêm đường PSK-TLS vào component phòng trước.
- Chưa biết đoạn dongle ↔ cloud có mã hoá không. Phải bắt thử bằng chính proxy (hoặc `tools/lux_proxy.py`) trước khi hứa là đọc được.

### 11.5 Đã làm: select loại pin / hãng pin / dung lượng chì-axit

- `components/luxpower_sna/battery_codes.py` (mới): bảng mã mục 11.2, dùng chung cho select và text sensor.
- `LuxpowerSNASelect` thêm hai khả năng: `set_values` (chỉ số option → giá trị trường, vì mã hãng pin thưa) và `set_require` (chỉ cho ghi khi trường khác trong cùng thanh ghi đúng giá trị). Select cũ không đổi hành vi.
- Select mới (trong `select.py`, tắt trong yaml): `battery_type` (bit 8–9), `lithium_battery_brand` (bit 10–14, chỉ ghi khi loại = Lithium), `lead_acid_capacity` (bit 10–14, chỉ ghi khi loại = Chì-axit). Cả ba đọc-sửa-ghi đúng trường bit trên thanh ghi 0, và từ chối ghi khi chưa đọc được thanh ghi 0.
- Text sensor chỉ đọc (bật trong yaml): `hold_battery_type`, `hold_lithium_battery_brand`, `hold_lead_acid_capacity` (hai cái sau hiện "n/a" khi loại pin không khớp).
- Muốn đổi sang hãng khác khi đang là chì-axit: đổi `battery_type` sang Lithium trước, đợi thanh ghi 0 cập nhật, rồi mới chọn hãng. Đổi loại pin xong, trường bit 10–14 vẫn giữ giá trị cũ cho tới khi chọn lại, nên phải chọn lại hãng/dung lượng.
- Chưa kiểm trên inverter thật. Ghi vào thanh ghi 0 là FC6 như app, nhưng nên thử khi inverter ở trạng thái an toàn và đối chiếu giá trị với app.

### 11.6 Vai trò tài khoản (dealer/installer) mở thêm gì trên họ SNA

Bóc từ `checkVisible(userData)` của 431 tham số `PARAM` (script `F:\Developers\LuxCloud\analysis\role_gating.py`, kết quả `role_gating.json`, `role_gating_sna.txt`). Với các tham số thuộc họ SNA:

- 51 tham số có điều kiện theo vai trò, 22 chỉ theo loại thiết bị/firmware, 2 luôn hiện.
- Hầu hết điều kiện vai trò chỉ là **"không phải VIEWER"** (`!isViewer`, `!ROLE.VIEWER.equals(role)`). Nghĩa là tài khoản owner đã thấy gần hết; đăng nhập dealer không mở thêm nhiều cho SNA.
- Chỉ một ít tham số đòi `isAdmin` (ví dụ `HOLD_OFFLINE_TIMEOUT`, `HOLD_DISCHG_POWER_PERCENT_CMD` cho vài dòng máy), tức quyền cao hơn dealer.
- Các tham số `checkVisible` không được ghi đè (mặc định ẩn ở mọi vai trò trên giao diện cloud): `HOLD_NOMINAL_BATTERY_VOLTAGE` (148), `HOLD_OUTPUT_CONFIGURATION` (145), `HOLD_BATTERY_WARNING_RECOVERY_VOLTAGE/SOC` (163/165), `HOLD_BATTERY_LOW_TO_UTILITY_VOLTAGE/SOC` (166/167), `HOLD_OPTIMAL_CHG_DISCHG_TIME` (126). Màn **local** native của SNA vẫn cho chỉnh các mục này (một phần), nên local rộng hơn giao diện cloud.
- Điều kiện còn lại phụ thuộc loại máy (`isSnaSeries`, `isSnaSeriesOrGeta`, `isGen3Series`...) và phiên bản firmware (`getSlaveVersionValue() >= 33/34/36`, `getFwVersionValue() >= 34`); ví dụ `MODEL_BIT_BATTERY_TYPE` và `MODEL_BIT_LITHIUM_TYPE` yêu cầu slave firmware từ 33–34 với tài khoản viewer.

Về bắt gói: chế độ local nối `10.10.10.1:8000` (AP của dongle). Chế độ cloud: log app in địa chỉ dạng `http://as.luxpowertek.com/WManage/...`, nhưng **trên đường truyền là TLS**: PCAPdroid (21:51–21:57, 8/12/2026) chỉ thấy kết nối TCP 443 tới 8.212.6.81 với SNI `as.luxpowertek.com`, không có gói HTTP rõ chữ nào. Nhận định ban đầu (HTTPS, không đọc được) là đúng; bắt gói trên điện thoại không lộ JSON hay thanh ghi thô.

### 11.7 Đọc trực tiếp từ app trên điện thoại (2026-12-08, chế độ cloud, giao diện mới)

Chỉ đọc chữ và ảnh màn hình qua adb, không bấm công tắc/nút ghi nào. Thiết bị: app hiển thị **"SNA 6K"**, SN 61430V1169, firmware `cBaa-33919A`. Menu **Remote Setting**:

| Nhóm | Mục | Đọc được | So với repo |
|---|---|---|---|
| (đầu trang) | Time, Firmware Version, LCD Version | 2026/12/08 21:24:09, `cBaa-33919A`, trống | giờ inverter: chưa có FC16 |
| Basic | **General** | Standby/Normal, Restart Inverter, Buzzer Enable, **Grid Loss Warning Clear**, Max AC Input Power (kW) = 9, **Rule** = "0: EU (General 50Hz)" | Rule = `MODEL_BIT_RULE`, thanh ghi 0 bit 0–4 (xem 11.11, có sensor `hold_rule`); Grid Loss Warning Clear là mới, không có thanh ghi trong app |
| Basic | **EPS Output** | PV Grid Off Enable, EPS Voltage 230 V, EPS Frequency 50 Hz, **AC Input Range** = "0: APL (Utility Range 90–280V 20ms)" | AC Input Range = `HOLD_LINE_MODE_INPUT` (reg 146, đã có dạng thô) |
| Basic | **Hybrid Setting** | PV&AC Take Load Jointly, Export to Grid, Export Power Percent = 0 %, **Grid CT Connection** | Grid CT Connection là mới |
| Advanced | **Parallel** | System Type = No Parallel, Set Composed Phase = Phase R, Battery Shared | reg 112/113, đã nhận diện |
| Advanced | **PV Setting** | PV Input Mode = "4: Independent MPPT inputs" | reg 20, có |
| Advanced | **Fan Speed control** | Fan 1/2 Max Speed = 70 %, Fan speed slope 1/2 | **mới** (`BIT_FAN_n_MAX_SPEED`, `FUNC_FAN_SPEED_SLOPE_CTRL_n`) |
| — | All to Default | nút Reset | không dùng |
| — | **Battery Setting** | Battery Shared, Battery Type = Lithium, Batt Discharge Control = SOC, Lithium Brand = "6: Luxpower", Battery Charge/Discharge (liên kết) | loại pin, hãng pin: đã làm ở 11.5 |
| — | Working Mode Setting, Generator Port Setting, Other Setting, Battery Charge/Discharge | **chưa đọc** (script điều hướng thoát nhầm ra danh sách plant) | — |

Lưu ý khi đối chiếu:

- **Max AC Input Power hiển thị theo kW (giá trị 9)**. Sensor `hold_max_ac_input_power` của repo đang đặt đơn vị W, hệ số 1. Cần đọc giá trị thô từ ESP rồi kiểm tra đơn vị (có thể thô là 9 hoặc 9000 hoặc 90) trước khi tin đơn vị.
- **Danh sách hãng pin mâu thuẫn giữa các họ máy**: ví dụ mã 14 là WECO ở danh sách SNA nhưng là Green Battery ở danh sách 12K; mã 19–21 là CROWN/Revov/Beebeejump (SNA) so với Sunwoda/Renogy, Aobo, Weco (12K và trang h5). Hộp chọn trên điện thoại hiện 19: Sunwoda/Renogy, 20: Aobo, 21: Weco, 22, 28, tức khác cả hai. Vì ghi sai mã hãng có thể đổi cách inverter nói chuyện với BMS, `battery_codes.py` đã siết lại: select chỉ cho các mã mà mọi danh sách đều thống nhất (0, 1, 2, 5, 6); mã khác chỉ hiện dạng "code N (not verified for SNA)" ở text sensor.
- Mục 11.2 ở trên ghi bảng hãng pin lấy từ trang `batterySetting.html` (kiểu 12K); bảng đó **không** dùng cho SNA, xem hai gạch trên.
- Giao diện mới (Vue, `assets/h5`) có thêm tham số mà trang HTML cũ không có: `BIT_LITHIUM_TYPE_2`, `BIT_BAT_CONNECT_SETTING`, `FUNC_NTC_DETECTION`, `HOLD_VBAT_START_DERATING`, trang `BATTERY_CALIBRATION`. Trang Battery Setting của máy cụ không hiện các mục này.

### 11.8 Vì sao app "đọc tất cả" một lần được (nút READ)

Không có giao thức đặc biệt. Nút READ (`Lv2RemoteSetFragment`, `ReadMultiParamTask`) làm tuần tự các yêu cầu đọc khối thanh ghi hold (FC3):

- Chế độ cloud: mỗi khối là một `POST web/maintain/remoteRead/read` với `{inverterSn, startRegister, pointNumber, autoRetry:true}`. Cloud gửi FC3 xuống dongle, nhận thanh ghi thô, **giải mã thành JSON theo tên** (`HOLD_*`, `FUNC_*`, `BIT_*`), app gộp các khối vào một JSON rồi đưa cho trang web hiển thị. Trước khi đọc app xoá cache cũ.
- Khối đọc: họ SNA/Type6 đọc 7 khối × 40 thanh ghi tại 0, 40, 80, 120, 160, 200 và 240 (`LuxReadInput7Command.START_REGISTER`). AC charger chỉ 6 khối đầu. Nếu `Inverter.supportRead127Register()` (cờ `protocolVersion >= 4` do cloud cấp trong bản ghi inverter) thì đọc **127 thanh ghi mỗi yêu cầu**: chỉ 2 khối (0 và 127) phủ 254 thanh ghi; MidBox thêm 254 và 2032.
- Chế độ local làm giống hệt qua TCP 8000 (`readMultiHold(start, count)`).
- Repo đọc 6 khối × 40 như app cho họ SNA. Hai thứ chưa làm: khối 240–279 (chưa rõ app đọc hold hay input ở khối này) và thử đọc 127 thanh ghi một lần để giảm từ 6 lượt xuống 2 (đọc thuần, rủi ro thấp, nhưng bộ đệm nhận của ESP phải chứa đủ khung và chưa biết dongle/inverter của cụ có trả lời được).
- Ghi chú: trong code app nhánh đọc khối 600 cho SNA không bao giờ chạy được (điều kiện nằm sau một nhánh bắt hết SNA).

**Working Mode Setting** (đọc 21:42, chỉ xem): biểu đồ 24 giờ cùng bốn mục: 01 AC Charge Setting, 02 AC First Mode, 03 Forced Discharge Setting, 04 Self Consumption (không có mục con). Biểu đồ đang chỉ có thanh Self Consumption xanh, các hàng khung giờ còn lại trống. App **không** hiện mục "Forced Charge" theo khung giờ cho máy này, dù repo có công tắc `charge_priority` (FUNC_FORCED_CHG_EN, thanh ghi 21 bit 11) và các khung giờ forced charge (76–81). Chưa mở ba mục con nên chưa có giá trị khung giờ.


### 11.9 Phát hiện từ log điện thoại (logcat, 21:13–21:43)

- Lần READ lúc 21:13 gửi đúng **2 yêu cầu** `remoteRead/read` cách nhau 0,7 giây. Họ SNA dùng 40 thanh ghi sẽ gửi 7 yêu cầu, nên máy này nhiều khả năng ở nhánh đọc 127 thanh ghi (2 khối: 0 và 127), tức `protocolVersion >= 4`.
- Phản hồi cloud là JSON có `valueFrame` (base64, 254 byte = 127 thanh ghi) cùng các trường đã giải mã theo tên (`HOLD_*`). Dòng log bị cắt ở 4096 ký tự. Khối cache em giải mã được **không khớp** bố cục hold 0–126 (ví dụ `HOLD_PV_INPUT_MODE`=4 trong JSON nhưng thanh ghi 20 thô = 50), nên chưa dùng làm căn cứ.
- Tên trang web trong app (đường dẫn `#/...`): `generatorFunction`, `acCouplingFunction`, `OtherSetting`, `workingModeSetting`, `userCenterDetail`, `firmwareUpdate`.
- Log có token đăng nhập và số serial dongle; không ghi vào repo.


### 11.10 Kết quả bắt gói thử bằng PCAPdroid (lọc riêng app LuxCloud)

- Bắt trong lúc cụ bấm READ ở màn Remote Setting. File ở `F:\Developers\LuxCloud\pcap\` (chứa token, không đưa vào repo): 123 gói, một luồng TLS tới `as.luxpowertek.com:443`, không có HTTP rõ chữ.
- Kết luận: đường app↔cloud mã hoá TLS, không khai thác được từ điện thoại nếu không chặn TLS (cần chứng chỉ người dùng, app thường không tin). Dòng log `http://...` chỉ là chuỗi in ra.
- Việc cần làm để biết thanh ghi của Fan speed, Rule, Grid CT, Grid Loss Warning Clear: không dùng cloud mà so **giá trị thô của ESP** với giá trị app hiển thị (Fan 1 và 2 cùng bằng 70 có thể gói chung một thanh ghi, 0x4646 = 17990).

### 11.11 Giải nốt các thanh ghi "reg: null" (2026-12-08, vòng 3)

Bóc lại toàn bộ 431 lớp `PARAM` trong `PARAM.java` (script `getStartRegister()` có tính hằng `CipherSuite.*`). Kết quả:

- jadx chỉ giấu **3** thanh ghi thành hằng `CipherSuite`. Đã đối chiếu với `tools/registermap.h` (tài liệu V16) và khớp cả ba:

| Tham số app | Hằng jadx | Thanh ghi | `registermap.h` |
|---|---|---:|---|
| HOLD_SPEC_LOAD_COMPENSATE | `TLS_DH_anon_WITH_CAMELLIA_256_CBC_SHA` (0x89) | 137 | `spec_load_comp`, W |
| HOLD_FLOATING_VOLTAGE | `TLS_DHE_PSK_WITH_AES_128_CBC_SHA` (0x90) | 144 | `float_chg_volt`, 0,1 V, 50,0–56,0 V |
| HOLD_VREF_ADJUSTMENT_TIME_CONSTANT | `TLS_RSA_WITH_CAMELLIA_128_CBC_SHA256` (0xBA) | 186 | `vref_filter_time`, s |

- Màn SNA local ghi `HOLD_FLOATING_VOLTAGE` (điện áp sạc float, thanh ghi 144). Repo trước đó chưa đọc nó. Đã thêm sensor chỉ đọc `hold_floating_voltage` (scale 0,1 V, chưa kiểm trên thiết bị) vào `sensor.py`, **chưa bật trong yaml** (nằm trong danh sách comment).
- Còn lại 248 tham số không có `getStartRegister()` nào. Chúng gồm tiêu đề trang/nút (BASIC_SETTING, GENERAL, RESET...), và các tham số mà **chỉ cloud biết thanh ghi**: `BIT_FAN_n_MAX_SPEED`, `FUNC_FAN_SPEED_SLOPE_CTRL_n`, `FUNC_GRID_CT_CONNECTION_EN`, `FUNC_BAT_CHARGE_CONTROL`, `FUNC_BAT_DISCHARGE_CONTROL`, `FUNC_SNA_BAT_DISCHARGE_CONTROL`, `HOLD_SYSTEM_CHARGE_SOC_LIMIT`, `HOLD_SYSTEM_CHARGE_VOLT_LIMIT`, `FUNC_NEUTRAL_DETECT_EN`, `BIT_CT_SAMPLE_RATIO`, `BIT_PVCT_SAMPLE_*`, `BIT_OUT_CT_POSITION`... Cho nên **bóc thêm APK không ra được thanh ghi của Fan speed, Grid CT Connection, Grid Loss Warning Clear**. Chỉ còn hai đường: (a) tài liệu giao thức V16 nếu có, (b) so giá trị thô trên thiết bị thật (mục 11.12).
- `MODEL_BIT_*` (từ `LocalMidSetFragment`, đều nằm trong thanh ghi 0/1 dạng 32 bit, thanh ghi 0 là nửa thấp):

| Trường | Bit bắt đầu | Số bit | Ghi chú |
|---|---:|---:|---|
| MODEL_BIT_RULE | 0 | 5 | quy tắc lưới/vùng; app hiện "0: EU (General 50Hz)" |
| MODEL_BIT_RULE_MASK | 15 | 1 | |
| MODEL_BIT_POWER_RATING | 5 | 3 | |
| MODEL_BIT_BATTERY_TYPE | 8 | 2 | đã làm (11.5) |
| MODEL_BIT_LITHIUM_TYPE / LEAD_ACID_TYPE | 10 | 5 | đã làm (11.5) |
| MODEL_BIT_MEASUREMENT | 16 | 1 | |
| MODEL_BIT_METER_BRAND | 17 | 2 | |
| MODEL_BIT_US_VERSION | 19 | 1 | |
| MODEL_BIT_METER_TYPE | 20 | 1 | nằm ở thanh ghi 1 bit 4 |
| MODEL_BIT_WIRELESS_METER | 25 | 1 | thanh ghi 1 bit 9 |

  Đã thêm sensor chỉ đọc `hold_rule` (thanh ghi 0, mask 0x1F), chưa bật trong yaml. **Không nên ghi** trường Rule từ ESP: đổi quy tắc lưới là thay đổi an toàn lưới.
- Trạng thái kiểm tra: mới đổi `sensor.py` + comment trong `luxpower.yaml`. `esphome config homehna.yaml` (ESPHome 2026.4.3) **qua** khi bật thử cả 3 sensor trong bản sandbox (đã trả sandbox về như cũ). **Chưa compile lại**, chưa nạp thiết bị.

### 11.12 Việc còn lại (theo thứ tự)

1. Compile lại (sandbox `F:\Developers\LuxCloud\build`, 7-10 phút) trước khi nạp; `esphome config` đã qua.
2. Nạp bản chỉ có `hold_dump` (không có entity ghi) lên ESP .10 và so thanh ghi thô với màn app: Fan 1/2 max = 70 (có thể gói chung 0x4646 = 17990), Rule 0, Export 0 %, Max AC Input 9 kW (kiểm đơn vị so với sensor W), EPS 230 V/50 Hz, PV mode 4, hãng pin 6, Floating voltage. Từ đó mới xác định được thanh ghi Fan speed, Grid CT, Grid Loss Warning Clear.
3. Chưa đọc trong app: Generator Function, AC Coupling Function, Smart Load Function, Other Setting, các trang con AC Charge / AC First / Forced Discharge. Cần cụ mở từng trang (không tự bấm khi cụ đang cầm máy).
4. Chưa làm: FC16 + đặt giờ inverter (thanh ghi 12–14), đọc khối 127 thanh ghi, PSK-TLS cổng 8000, tuỳ chọn param dongle C3/C4.

### 11.13 Thử bắt gói dongle ↔ cloud bằng proxy trên PC (2026-12-08, vòng 4)

Cách làm: Draytek (192.168.100.254) gán `dongle.luxpowertek.com` về PC (192.168.100.39), `tools/lux_sniff.py` (proxy thụ động, chuyển tiếp nguyên byte, chỉ ghi log) nối tiếp lên cloud. Kết quả:

- Dongle (SN `DG60706845`) nói **TCP thuần, khung `A1 1A`** tới cổng 4346, đọc được chữ rõ. Không TLS, không websocket. Không có bước đăng nhập riêng: SN dongle nằm trong mỗi khung, kể cả nhịp tim (`tcp_fn 0xC1`, 19 byte, cloud trả lại nguyên khung). Proxy chuyển tiếp các byte này nên cloud thấy như nối thẳng.
- Khi nối, dongle tự đẩy lên khối hold 0–79 và các khối input 0–126, 127–253, 254–380. Thanh ghi 0 = 0x1AC0 khớp app: Rule 0, 6 kW, Lithium, hãng 6 (Luxpower). Thanh ghi 20 = 4. Thanh ghi 2–9 là SN ASCII.
- **Không thấy lệnh nào từ cloud xuống khi cụ bấm READ trong app** (cloud có thể trả từ dữ liệu đã lưu). Vì vậy chưa lộ được số thanh ghi Fan speed, Grid CT, Grid Loss Warning Clear.
- Server: `dongle.luxpowertek.com` = 120.79.53.27 (từ PC không nối được cổng nào, nhưng dongle nối được qua router); `vn` = 47.237.122.22 nhận TCP nhưng **không trả lời nhịp tim** (không biết SN này); `sea` = 47.81.11.236 trả lời. `sea` gửi `tcp_fn 0xC4` với nội dung `120.79.53.27,4346` (đặt server), dongle chấp nhận rồi đóng kết nối. Lệnh này đi qua proxy nên dongle nhiều khả năng giờ lưu địa chỉ dạng IP; từ đó chuyển hướng bằng DNS không còn tác dụng.
- Sai lầm đã gặp: mục LAN DNS ghi `.luxpowertek.com` (dấu chấm đầu) là **wildcard**, làm điện thoại trên Wi-Fi không vào được cloud (gateway timeout). Dongle cũng offline một lúc khi proxy không nối được cloud. Đã xoá mục DNS, dongle online lại.
- Tên máy chủ trong app: `DONGLE_SERVER_LOCAL = dongle.luxpowertek.com,4346`, `DONGLE_SERVER_VN = vn.luxpowertek.com,4346`.
- Muốn thử lại: chuyển hướng theo IP `120.79.53.27:4346` ở Draytek (policy route) tới một máy Linux/WSL dùng `iptables REDIRECT`, và máy đó phải nối được 120.79.53.27. Hoặc dùng bản ESP `hold_dump` (mục 11.12).

### 11.14 Đọc thô toàn bộ hold 0–279 từ ESP (2026-12-08 đêm, vòng 5)

Nạp bản `hold_dump` lên ESP .10 (nạp qua OTA gốc cổng 3232), đọc log `homehna/debug` trên broker. Dữ liệu thô: `F:\Developers\LuxCloud\analysis\hold_dump_20261208.txt` (ngoài repo). Đã nạp lại **bản production gốc** lên ESP sau khi lấy xong (md5 `51140d0e…`, thiết bị online, reset reason `Reboot request from esphome.ota`).

**Đối chiếu với màn app (đều khớp):**

| Thanh ghi | Giá trị thô | Giải mã | App |
|---|---|---|---|
| 0 | 0x1AC0 | Rule 0, 6 kW, Lithium, hãng 6 | SNA 6K, Lithium, Luxpower, Rule 0 |
| 20 | 4 | PV input mode | "4: Independent MPPT" |
| 21 | 0x0381 | EPS, AC charge, bit 8, bit 9 | |
| 90, 91 | 230, 50 | EPS V / Hz, **scale 1 (đã kiểm)** | 230 V, 50 Hz |
| 103 | 0 | Feed-in power % | Export Power 0 % |
| 110 | 0x0481 | bit 0 PV grid off, bit 7 buzzer, bit 10 take load jointly | PV Grid Off, Buzzer, PV&AC Take Load Jointly |
| 112, 113 | 0, 1 | không song song, pha R | No Parallel, Phase R |
| 120 | 0x0090 | điều khiển xả = SOC (bit 4–5 = 1), bit 7 | Batt Discharge Control = SOC |
| 144 | 540 | float 54,0 V | |
| 146 | 0 | line mode | "0: APL" |
| 148, 149 | 480, 588 | 48,0 V danh định, 58,8 V cân bằng | |
| **176** | **90** | **đơn vị 0,1 kW, tức 9,0 kW** | **Max AC Input 9 kW** |

- **Max AC Input Power**: thô là 90 = 9,0 kW, nên sensor `hold_max_ac_input_power` đã sửa scale từ 1 thành 100 (đơn vị W). Trước đó sẽ hiện 90 W.
- **Đồng hồ inverter** (thanh ghi 12–14): các byte theo thứ tự năm-2000, tháng, ngày, giờ, phút, giây (ví dụ `0x0C1A 0x1708 0x1202` = 2026-12-08 23:02:18), đúng giờ thực lúc đọc. Giá trị đổi theo từng lần đọc (`HOLD CHANGED reg 13/14`).
- **Fan speed (70 %)**: **không có** giá trị 70 hay 0x4646 ở hold 0–279. Thanh ghi 253 = 10, 254 = 30, 258 = 0x3B17 chưa rõ nghĩa. Vậy fan max speed của firmware này không nằm trong dải đọc được bằng FC3 0–279 (có thể cloud tự lưu, hoặc ở dải khác như 600+, 1000+, 2032). Chưa xác định; bắt gói cloud cũng chưa lộ ra (mục 11.13).
- Grid CT Connection, Grid Loss Warning Clear: cũng chưa tìm thấy.
- Dongle trả lời FC3 ở khối 240–279; các thanh ghi trong khối này hầu hết bằng 0.

**Sự cố khi nạp (để tránh lặp lại):** bản build đầu dùng `secrets.yaml` mẫu trong thư mục build (mỗi mật khẩu 1 ký tự), nên ESP vào Wi-Fi nhưng không đăng nhập được MQTT và báo offline vài chục phút. Đã lấy mật khẩu MQTT/OTA thật từ VM vào thư mục build (ngoài repo), build lại, nạp qua OTA gốc (bản đang chạy lúc đó dùng mật khẩu mẫu), rồi nạp lại bản production. Lần đầu em còn thử đường nút "Firmware Update" (HTTP OTA qua `ota.sfdp.net`), đã trả file trên server về bản gốc.

**Mã thay đổi:** `hold_dump` giờ in lại mỗi 5 phút (lần đầu thường xảy ra trước khi MQTT nối nên log mất) và, chỉ khi bật `hold_dump`, đọc thêm khối 240–279 (bộ đệm hold mở rộng lên 280). Khi tắt `hold_dump` hành vi như cũ.
