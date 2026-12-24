# Licensing

SY1 is free software under the GNU General Public License, version 3 only (`GPL-3.0-only`, full text in
[LICENSE](LICENSE)). If you give someone a firmware built from it, give them its source under the same licence too.

| Files | From | Licence |
| --- | --- | --- |
| `sy1/`, `fw/app/sy1_host.c`, `tests/`, `tools/` (but `fw_package.py`), `MANUAL.md`, `docs/`, `play.cmd` | SY1 | GPL-3.0-only |
| `docs/updater.js` | cut down from fm1_open's `sdk/WebUpdate.js` | GPL-3.0-only with fm1_open's linking permission: [LICENSES/fm1_open-LICENSE.md](LICENSES/fm1_open-LICENSE.md) |
| `tools/fw_package.py` | a port of fm1_open's `sdk/Package.cs` | MIT, as the original: [LICENSES/fm1_open-THIRD_PARTY.md](LICENSES/fm1_open-THIRD_PARTY.md) |
| `fw/app/` files marked `GPL-3.0-only WITH GPL-3.0-linking-exception` | M-VAVE's [fm1_open](https://github.com/m-vave/fm1_open) app | GPL-3.0-only with fm1_open's linking permission: [LICENSES/fm1_open-LICENSE.md](LICENSES/fm1_open-LICENSE.md) |
| `fw/app/hb_module.h` | [fm1-dock](https://github.com/joakimeriksson/fm1-dock)'s module interface | GPL-3.0-only |
| `fw/app/felucca_font.h` | the Terminus font (ter-u16n), as rendered by fm1-dock | SIL OFL 1.1: [LICENSES/Terminus-LICENSE.txt](LICENSES/Terminus-LICENSE.txt) |

The firmware links with fm1_open's binary SDK, which is not in this repository and keeps its own terms. The built
package, `docs/SY1.fwsc`, contains the parts of it that the FM-1 needs.

"M-VAVE" and "FM-1" are names of M-VAVE; "Syncussion" and "SY-1" are Pearl's; "BRAP SY1" is Subconscious
Communications'. SY1 is not made or endorsed by any of them.
