# Local viewmodel converter

The Windows x64 release includes this tool and its Python runtime. Players only need a local Half-Life 2 installation for its weapon assets. Conversion works offline and reads the game files without modifying them.

When Half-Life 2 VR is installed, the launcher additionally invokes
`converter.exe --vr "<Half-Life 2 VR/hlvr>" "<new cache file>"` in a staging
directory. This reads loose VR assets locally. The HRV1 file contains sized
weapon records with four attachment positions in metres, native texture blocks
and triangle lists grouped by rigid part. Keep the generated cache local.
For optional WARP coverage place a converted file at
`HRVR_Original/build/dimobox_hlvr1.dat` before running `build.ps1 -Tests`.

## Building from source

Use 64-bit CPython 3.12 and PowerShell on Windows 10 or later. From the directory containing this file, run the following command.

```powershell
.\build.ps1 -Python python.exe
```

The first build creates a private virtual environment under `HRVR_Original/build/hl2-import-tools` and installs the pinned build dependencies from PyPI. Use `-Offline` for subsequent builds with the same environment. Distribute the whole `HRVR_Original/build/hl2-converter` directory, including `_internal` and `notices`.

## Testing the converter

Run the following command from the directory containing the built executable. Use a fresh output directory and replace the example paths.

```powershell
$game = Read-Host "Full path to the hl2 directory inside Half-Life 2"
$output = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
.\converter.exe $game $output
```

The input directory must contain the local `hl2_misc`, `hl2_textures` and `hl2_sound_misc` VPK directories and their volumes. The expected output is 13 HVM meshes, 13 HVA animation sets and 22 WAV files. The launcher packs these staging files into a local archive. Exclude all converted resources from public packages.
