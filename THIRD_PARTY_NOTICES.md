# Third-party source and asset notices

This repository does not assign a blanket license to BOWTZ-owned source files. The following third-party scopes retain their respective licenses and notices.

- **InkTag shared App V2 protocol source:** files under [`BOWTZ/porting/upstream/ink-tag-nrf52811/`](BOWTZ/porting/upstream/ink-tag-nrf52811/) declare `AGPL-3.0-only` in [`NOTICE.md`](BOWTZ/porting/upstream/ink-tag-nrf52811/NOTICE.md); full license text is in [`LICENSE`](BOWTZ/porting/upstream/ink-tag-nrf52811/LICENSE). These terms do not automatically license unrelated BOWTZ code.
- **Noto Sans SC generated glyph subset:** `BOWTZ/porting/reference_ui_font.h` is generated from Noto Sans SC under SIL Open Font License 1.1. The raw font is not included. See [`NOTO_SANS_SC_OFL.txt`](BOWTZ/porting/NOTO_SANS_SC_OFL.txt).
- **Chinese lunar/calendar data:** `BOWTZ/porting/reference_calendar_data.h` was generated with lunar_python 1.4.9; its MIT notice is retained in [`LUNAR_PYTHON_LICENSE.txt`](BOWTZ/porting/LUNAR_PYTHON_LICENSE.txt).
- **ATC TLSR build bootstrap support:** the retained third-party MIT notice is [`ATC_TLSR_Paper_LICENSE.txt`](BOWTZ/tlsr8359/ATC_TLSR_Paper_LICENSE.txt).
- **Telink SDK and TC32:** proprietary SDK components, prebuilt libraries and compiler/toolchain are excluded from Git because the vendor files carry confidential/commercial-license notices. Obtain them through an authorized source.
