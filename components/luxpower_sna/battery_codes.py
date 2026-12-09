"""Battery model-bit codes in HOLD register 0 (HOLD_MODEL, low word).

Source: LuxCloud app 5.0.1 (batterySetting.html + LocalMidSetFragment model-bit write).
Register 0 also holds power rating, meter type/brand etc., so every write must be a
read-modify-write of the masked field only.

    bits 8-9   battery type: 0 no battery, 1 lead-acid, 2 lithium
    bits 10-14 lithium brand (type 2)  OR  lead-acid capacity (type 1)
"""

BAT_TYPE_REG = 0
BAT_TYPE_MASK = 0x0300
BAT_TYPE_SHIFT = 8
BAT_TYPE_OPTIONS = ["No Battery", "Lead-acid", "Lithium"]
BAT_TYPE_LEAD_ACID = 1 << BAT_TYPE_SHIFT      # (reg & mask) value for lead-acid
BAT_TYPE_LITHIUM = 2 << BAT_TYPE_SHIFT        # (reg & mask) value for lithium

BAT_FIELD_MASK = 0x7C00
BAT_FIELD_SHIFT = 10

# Brand codes. The LuxCloud app builds this list per inverter family (PARAM.getLithiumOptions_*)
# and the lists DISAGREE for most codes (e.g. 14 = WECO in the SNA list but Green Battery in the
# 12K list; 19-21 = CROWN/Revov/Beebeejump vs Sunwoda/Renogy, Aobo, Weco). A wrong brand code
# can change how the inverter talks to the BMS, so the select only offers the codes on which the
# SNA list, the 12K list and the app's own h5 page agree. Phone check on the user's SNA 6K
# (FW cBaa-33919A, 8 Dec 2026): current brand shows "6: Luxpower".
# field value -> label (the app shows "N: name"; keep that so it can be cross-checked in the app)
LITHIUM_BRANDS = {
    0: "0: Standard",
    1: "1: HINA / HINAESS",
    2: "2: Pylon / Freedom Won / Hubble / Blue Nova",
    5: "5: GSL",
    6: "6: Luxpower",
}
LITHIUM_VALUES = sorted(LITHIUM_BRANDS)
LITHIUM_OPTIONS = [LITHIUM_BRANDS[v] for v in LITHIUM_VALUES]
# index == field value, for the read-only text sensor (unlisted codes are shown as unverified)
LITHIUM_TEXT = [LITHIUM_BRANDS.get(v, f"code {v} (not verified for SNA)") for v in range(32)]

# field value n -> (n+1)*50 Ah, 50 Ah .. 1600 Ah
LEAD_ACID_OPTIONS = [f"{(n + 1) * 50}Ah" for n in range(32)]
