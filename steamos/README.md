# SteamOS / Proton support

Tested with LegoCity Expanded 0.2.0 and Proton 11.0 on one Steam Machine. Not tested on a Steam Deck.

| Problem under Proton | What is here |
|---|---|
| Setup.exe aborts: Wine's `cabinet.dll` has no Compression API (`CreateDecompressor`, LZMS) | `cabinet/` - a `cabinet.dll` with the three calls Setup makes, on top of wimlib's LZMS decompressor |
| Setup.exe: "the game's code address is taken in this process" (Wine puts Setup at 0x140000000) | `rebase.py` - writes a copy of Setup.exe with another image base. Linking Setup with `/BASE:0x200000000` should fix it at the source |
| The mod is not loaded | DLL overrides for `dinput8` and `d3d11` |
| Loading takes minutes with the graphics pack | `lcufast.dll` |

## lcufast.dll

For every shader the game creates, 3Dmigoto tries several names in `ShaderFixes` (about 13,500 files), and nearly all
of them do not exist. A file name lookup on Windows is cheap. Wine has to list the whole folder to prove that no name matches
in another letter case, about 4 ms each time.

3Dmigoto loads `lcufast.dll` through its own `proxy_d3d11` setting, so its `d3d11.dll` is not changed. The DLL reads the
folder's file names once, then answers "file not found" for names that are not there. Everything else goes to the disk as before,
and the D3D11 calls go to the system's (DXVK's) `d3d11.dll`.

| | before | after |
|---|---|---|
| start to main menu | 190 s, second start 137 s | about 16 s |
| 300 new shaders (`lcufast_bench.c`) | 2591 ms | 14 ms |

The "before" bench and the 137 s start were with `ShaderFixes` set to case-insensitive (`chattr +F`), which alone was not enough.

Files added to `ShaderFixes` by other programs while the game runs are not seen until a restart. `lcufast.log` in the game
folder shows that it is active (`hook 1`).

## Use

    steamos/build.sh                      # macOS or Linux, writes steamos/out/
    # copy install.sh, rebase.py, out/lcufast.dll, out/cabinet.dll to the SteamOS machine, close the game, then there:
    bash install.sh ~/Downloads/<folder with Setup.exe and the .lcupak files>
    bash install.sh --tweaks              # the mod is already installed

Undo lcufast: put `d3dx.ini.before-lcufast` back as `d3dx.ini`. The mod's uninstaller does not know about `lcufast.dll`
and the `.before-` copies; delete them by hand.

wimlib's LZMS sources are under the LGPL v3 or later; `build.sh` downloads them, they are not in this repository.
