# DigiTracker

A digivolution guide for **Digimon World 2003** on PlayStation. Press **Start** in the field and select **DIGITRACKER**.

See the next reachable forms for each partner and track the levels and stats they need. A question mark hides each name and portrait until you unlock that form.

![DigiTracker selected in the field pause menu](media/pause.png) ![Renamon at level 4 of 5 with a hidden form](media/locked.png)

<details>
<summary>Opening DigiTracker and switching partners · 10 seconds</summary>

![The pause menu opens DigiTracker. Switching partners shows locked and ready forms.](media/pause-menu.gif)

[Download the video with game audio (MP4)](https://github.com/buttersmash/DigiTracker/releases/download/v1.0.0/pause-menu.mp4)

</details>

<details>
<summary>Pages and requirements · 16 seconds · reveals unlocked forms</summary>

![Two prerequisite forms with one level remaining](media/requirements.png) ![An unlocked form and its completed requirements](media/unlocked.png)

![Moving through three pages of forms and switching partners with L1 and R1](media/forms-and-partners.gif)

[Download the video with game audio (MP4)](https://github.com/buttersmash/DigiTracker/releases/download/v1.0.0/forms-and-partners.mp4)

</details>

## Features

- View the next reachable digivolutions for each partner.
- Track level, skill, stat and resistance requirements with progress bars.
- Locked digivolutions have their names and portraits hidden until unlocked.
- New progression paths appear as you unlock forms.
- Animated partner switching and native game UI assets.
- No changes to existing digivolution requirements or game balance.

## Install

Use your own European **SLES-03936** disc. Any filename works. The US and Japanese versions of Digimon World 3 are unsupported.

1. Download the [Windows patcher](https://github.com/buttersmash/DigiTracker/releases/latest/download/DigiTracker-Windows.zip) and extract the entire ZIP.
2. Run `ApplyPatch.exe` and choose a single-track MODE2/2352 BIN or CHD. For **CHD only**, select your own `chdman.exe` from [MAME](https://www.mamedev.org/release.html) when prompted.
3. Open the **`.cue`** in the new **`patched`** folder beside your original. Keep the matching `.bin` in that folder.

Both files keep the original base name. For example, `Game.chd` or `Game.bin` produces `patched/Game.bin` and `patched/Game.cue`. Your original stays untouched.

**Using a different patcher?** Apply [DigiTracker.bps](https://github.com/buttersmash/DigiTracker/releases/latest/download/DigiTracker.bps) to a clean European BIN. Save the result in a new `patched` folder with the original BIN name. Copy your CUE into that folder, check that its `FILE` line names the BIN, and open the copied CUE. The Windows ZIP already contains this BPS.

## Source and credits

[Build and test the mod](BUILDING.md) · [Releases and checksums](https://github.com/buttersmash/DigiTracker/releases)

- **buttersmash**
- **GPT-6.3 Astra**
- [ReGame Labs](https://github.com/ReGame-Labs/dw3_decomp) — matching decompilation and disc tools, used under their [MIT license](licenses/ReGame-Labs.txt)

DigiTracker’s original code and documentation are available under the [MIT License](LICENSE).
