# Memory map

Stock `MFL.exe` coordinates. Rebuilt binaries use their own linker maps.

| Stock VA | Data | Basis |
| --- | --- | --- |
| `0x007ef820` | Current `PlayerInput[12]`, stride `0x4c` | REA at `0x004a5680` and reconstructed type assertions |
| `0x007efce0` | Previous `PlayerInput[12]`, same stride | REA observes the input copy |
| `0x007e7740` | Controller configuration, stride `0x80` | REA observes the per-EBX lookup |
| `0x007f01fc` | `PlayerSlot[4]`, stride `0x10` | Upstream symbol map and source assertions |
| `0x007ef804` | Tick counter | REA observes increment and a setup reset |
| `0x008b06e0` | `Car` stride `0xd04`, angular velocity at `+0x9bc`, angular speed at `+0x9e8`, current buffer at `+0x9a8` | Reconstructed layout and independent native reads in both games |
| `0x0072dfd8` | 1,280 native trail particles, stride `0x4c`, allocation bitmap at `0x00745c48` | The tinted smoke kind is at `+0x45`, its colour starts at `+0x0c` and its scale is at `+0x38`. The final word at `+0x48` is a callback slot. |
| `0x008c7460` | Shared race camera record, view factor at `+0x58`, RenderWare camera pointer at `+0x84` | `camera_race_setup` and `camera_update_view_window`. Read the modelling matrix at the camera frame plus `0x10`. |
| `0x00652f68` | Race phase | REA observes the race dispatch switch |
| `0x008c8860` | Eight animated course model slots, stride `0x50` | Stock decompilation and native reads across two copies. Clump at `+0`, three atomics at `+4`, `+8` and `+0xc`, cached XYZ at `+0x34`, path time at `+0x40` and spline pointer at `+0x44`. Clump and atomics have a local frame pointer at `+4`. The frame's modelling matrix begins at `+0x10`. The spline duration is at `+0xc`. |
| `0x008c5500` | Three physical spline objects on Rouabout and Tierra N, stride `0x58` | Spline pointer at `+0x00`, local clump at `+0x04`, cursor at `+0x08`, speed at `+0x0c`, collision body at `+0x3c`, body translation at `+0x4c`. |
| `0x008c53e0` | Shared rotating course object | Renderable pointers at `+0x00` and `+0x04`, two shadow transforms at `+0x34` and `+0xa8`, shadow quad coordinates at `+0x108` and `+0x114` written from a single float. |
| `0x008bed20` | Four equipped weapon slots, stride `0xb4` | Descriptor pointer at `+0xa8`, descriptor-specific state pointer at `+0xac` and player index at `+0xb0`. The descriptor table at `0x0060dc20` has nine 0x40-byte entries, with the stable ID at `+0` and the normalized charge callback at `+0x34`. |
| `0x006a7c78` | Four oil equip records, stride `0x10` | Remaining charge at `+0`, active flag at `+4`, owning weapon slot at `+8` and launcher clump at `+0xc`. |
| `0x006a6238` | 64 oil slick records, stride `0x68` | Age at `+0`, life fraction at `+4`, scale at `+0x14`, transform at `+0x18`. The eight-byte active bitmap is at `0x006a7d28`. Simulation-only ignition fields follow the matrix. |
| `0x006a7ce8` and `0x006a7c38` | Oil decal and shine particle pools | The PTank atomic pointer is at `+4` and the matrix staging buffer at `+0x1c`. The active count sits at `+4` of the PTank plugin extension. |
| `0x006a2a28` | 32 mortar shell records, stride `0x110` | Target at `+0`, active at `+4`, position at `+0x14`, model clump at `+0x48`, age at `+0x4c`, particle batch at `+0x58` and 15 trail points at `+0x5c`. The batch's particle pool starts at `+0x10`. |
| `0x006a4c28` | 100 explosion queue records, stride `0x24` | Damage and two force values occupy the first three words. Frames left is at `+0x10`, and the position and radius start at `+0x14`. The next slot index is at `0x006a5a38`. |
| `0x006c4140`, `0x006c51b0`, `0x006c57f8` | Impact emitter, flash and ground sprite pools | Emitters use stride `0xec`, with position at `+0xc0`, age at `+0xd0` and active at `+0xd8`. Sprite records use stride `0x60` and start with a modelling matrix. Their active bitmaps are at `0x006c51a8` and `0x006c57b0`. |
| `0x006a5dd0` | Five rocket flight records, stride `0x6c` | Position at `+0xc`, age at `+0x18`, owning player at `+0x3c`, active at `+0x50`, targets at `+0x54` and `+0x58`, model clump at `+0x5c` and ribbon at `+0x68`. The ribbon's particle batch pointer is at `+0x28`. |
| `0x006a7d38` | 32 mine records, stride `0x6c` | Transform at +0, sphere at +0x40, light at +0x54, model at +0x58, state at +0x60 and timer at +0x64. |
| `0x006a5a40` | Eight drum records, stride `0x44` | State at +0x2c, atomic at +0x30, root and spin frames at +0x34 and +0x38, flight time at +0x3c. |

See [INPUT_SYSTEM.md](INPUT_SYSTEM.md) for the relevant field offsets.
