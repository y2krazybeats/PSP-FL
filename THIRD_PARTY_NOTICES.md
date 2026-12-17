# Third-party notices

PSP-FL is licensed under the GNU General Public License v3.0 (see `LICENSE`). It is built with, or
ships with, the following third-party pieces. Their full license texts are in `licenses/`.

## Linked into EBOOT.PBP

| Component | Use | License | Text |
|---|---|---|---|
| [PSPSDK](https://github.com/pspdev/pspsdk) | PSP system libraries (graphics, audio, controls, power, USB) and the kubridge import stubs | BSD-3-Clause | `licenses/PSPSDK-BSD.txt` |
| [newlib](https://github.com/pspdev/newlib) (pspdev port) | C library | newlib licenses (BSD and other permissive licenses) | `licenses/newlib.txt` |
| [Inter](https://github.com/rsms/inter) | the UI font, rasterised into `src/core/font_data.h`, and the splash and icon lettering | SIL Open Font License 1.1 | `licenses/Inter-OFL-1.1.txt` |
| [Shine](https://github.com/savonet/shine) (v3.1.1) | fixed-point MP3 encoder for MP3 export (`src/mp3/`) | LGPL-2.0-or-later | `licenses/LGPL-2.0.txt` |
| [QR Code generator](https://github.com/nayuki/QR-Code-generator) by Project Nayuki | QR code rendering for Wi-Fi export sharing (`src/core/qrcodegen.c`) | MIT | `licenses/qrcodegen-MIT.txt` |

## Shipped as data (release download only)

| Component | Use | License | Text |
|---|---|---|---|
| TimGM6mb SoundFont by Tim Brechbill | the General MIDI instrument bank (`PSP/GAME/PSPFL/rompler/General MIDI/`) | GPL-2.0 | `licenses/GPL-2.0.txt` |

The General MIDI bank is the same one DS-FL ships; DS-FL's `tools/sounds/gm.py` builds it from
`TimGM6mb.sf2` (Debian/Ubuntu package `timgm6mb-soundfont`, upstream: MuseScore).
