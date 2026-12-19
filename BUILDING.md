# Building DigiTracker

Run the shell commands from the root of this repository on Ubuntu 24.04 x86-64 or WSL. Use Python 3.11 or newer. Keep the separate game checkout and extracted files local.

## Set up and test

```sh
sudo apt install build-essential python3 python3-venv git binutils-mipsel-linux-gnu gcc-mipsel-linux-gnu unzip wget
git clone --no-checkout https://github.com/ReGame-Labs/dw3_decomp.git source
git -C source checkout --detach 791932b757b358bb8228f851ce96f4d22ae112dd
git -C source submodule update --init --recursive
python3 tools/apply-mod.py
python3 tools/test-tracker.py
```

Edit the files under `mod/` and rerun the last two commands. The installer checks the upstream revision and stops on unexpected local edits. The tests compare DigiTracker with the game's unlock function for all 352 recipes and check menu behavior.

## Build the disc and BPS

Put a clean European SLES-03936 single-track MODE2/2352 BIN at `extracted/dw2003.bin`. Verify the raw BIN with `sha256sum extracted/dw2003.bin`. Its SHA-256 should be `fb70dc9a995aed628cf515cabc87c7b14e5142559076ec394dfe793ec3e26a04`.

```sh
(
    cd source || exit 1
    python3 -m venv .venv
    . .venv/bin/activate
    python3 -m pip install -r requirements.txt
    sh tools/dl_deps.sh
    python3 tools/extract_disc.py ../extracted/dw2003.bin disks/eu
)
sh tools/build-source.sh generate
sh tools/build-source.sh -j8 build/eu/AAA/PRO/STGDGLAB.PRO build/eu/AAA/PRO/FIELDSTG.PRO build/eu/AAA/PRO/STSTATUS.PRO
python3 tools/prepare-tracker-disc.py
sh tools/build-source.sh -j8
python3 tools/package-tracker.py
python3 tools/make-tracker-patch.py
```

For subsequent builds, skip the block in parentheses. The first pass measures the modified programs so the second can use their final disc locations. Packaging checks the rebuilt programs and sector checksums. The BPS generator also checks the clean track hash and requires the video settings sector to remain byte-for-byte identical.

The patch is `builds/tracker-patch/DigiTracker.bps`. The disc in `builds/patched/` is for your own use.

## Build the Windows kit

Use 64-bit Windows with Python 3.11+ on PATH and the .NET Framework 4.x compiler. No CHD tools are needed to build the ZIP.

After packaging the disc, run the following from PowerShell.

```powershell
.\tools\build-tracker-patch.ps1
```

The script regenerates the BPS and `ReleaseInfo.cs`, compiles the patcher, and writes `builds/DigiTracker-Windows.zip`. The ZIP includes the C# sources and checksums. To rebuild the BIN/CUE pair from PowerShell after the Ubuntu setup and generate step, run `.\tools\build-tracker.ps1` first.

## Run the Windows patcher from the command line

```powershell
.\ApplyPatch.exe "Game.bin"
.\ApplyPatch.exe "Game.chd" --chdman "C:\MAME\chdman.exe"
```

For CHD input, supply the path to your own [MAME](https://www.mamedev.org/release.html) `chdman.exe` as shown above. The interactive file picker asks for it only when you choose a CHD. The patcher never searches for executables automatically.
