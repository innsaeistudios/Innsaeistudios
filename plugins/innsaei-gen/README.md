# Innsaei Gen: AI clips inside a Resolume clip slot

An FFGL **source** plugin for Resolume Arena/Avenue 7 (Windows). In any clip slot you type a prompt and press **Generate**. The plugin creates the clip on Higgsfield with your own API key. When it's done, the clip plays right there as a seamless loop with the black background keyed out. You can use it like any other clip: layers, effects, BPM sync and so on.

```
Prompt ─▶ Check price ─▶ Generate ─▶ Higgsfield (queued → rendering) ─▶ download
       ─▶ ffmpeg: fit to canvas, loop crossfade, key black
       ─▶ plays on the GPU in this slot  +  saved .mov (HAP Alpha) for later
```

## Install (everything on E:)

1. Make a folder, e.g. `E:\Innsaei\Plugins`.
2. Copy `dist\InnsaeiGen.dll` into it.
3. Download an ffmpeg build **that has the HAP encoder**. The BtbN "win64-gpl" build has it (github.com/BtbN/FFmpeg-Builds → Releases → `ffmpeg-master-latest-win64-gpl.zip`), and so does the gyan.dev "full" build. Put `ffmpeg.exe` and `ffprobe.exe` from its `bin` folder **next to the DLL**.
4. In Resolume: if your version lets you add plugin folders (**Preferences → Video**), add `E:\Innsaei\Plugins` and restart Resolume. Otherwise copy the three files into `Documents\Resolume Arena\Extra Effects`, the folder Resolume always scans.
5. **Sources → Innsaei Gen**: drag it into a clip slot.

Clips are saved to `E:\Innsaei Clips` when an E: drive exists, otherwise to `Documents\Innsaei Clips`. Change this with **Account → Save folder**.

## Connect your Higgsfield account

1. Go to **console.higgsfield.ai** → API keys → create a key. You get a `KEY_ID` and a `KEY_SECRET`.
2. Add API balance in the console. **The API is billed in USD per generation from that API balance. It does not use the credits of a higgsfield.ai web plan.**
3. In the plugin, paste `KEY_ID:KEY_SECRET` into **Account → API key** and press Enter. The field clears itself, and its label changes to `API key OK ..abcd`.

The key is encrypted with Windows DPAPI, so only your Windows user can decrypt it. It is stored in `%APPDATA%\Innsaei\InnsaeiGen.json`. It is **never** written into your composition (`.avc`), so you can share compositions safely.

## Use it

| Group | Control | What it does |
|---|---|---|
| Generate | **Prompt** | What to make. Describe the subject; the plugin adds "on a pure black background" for you. |
| | **Model** | Seedance 2.0, Kling 3.0 Turbo/Pro, Happy Wan, LTX-2.5 Fast, Hailuo 2.3 (video); Z-Image Turbo, Soul V2, Recraft V4.1 (stills) |
| | **Aspect / Seconds / Quality** | Snapped to the nearest value the model allows (e.g. Kling only does 16:9, 9:16 and 1:1). |
| | **Black background** | Adds the black-background instruction (and sets Recraft's background to black). |
| | **Check price** | Asks Higgsfield what the current settings would cost. Nothing is spent. |
| | **Generate** | First press shows the price ("Generate $0.42?"). Press again within 60 s to spend it. |
| | **Cancel** | Stops polling and asks Higgsfield to cancel the job. |
| | **Status** | What's happening: Queued 12s → Rendering 48s → Downloading → Converting → Ready. |
| Playback | **Speed / Reverse / Restart** | Loop transport (0–2×). |
| | **Key out black / threshold / softness** | Live GPU luma key: raise the threshold if dark edges remain. |
| | **Fit** | Fit (letterbox, transparent bars), Fill (crop) or Stretch, onto Resolume's composition size. |
| Render | **Width / Height** | Canvas the clip is conformed to (default 1920×1080; set your LED/screen size; rounded to multiples of 4). |
| | **Loop fade (s)** | Length of the crossfade that joins the end back to the start (default 0.5 s). |
| Clip | **Clip** | The loaded clip (`.ihap`). Saved with your composition, so clips come back when you reopen it. You can also browse to older generations. |
| | **Open clips folder** | Opens the save folder in Explorer. |
| Account | **API key / Save folder** | See above. |

**Many generations at once:** each slot is its own generator. Fill a column with Innsaei Gen slots, give each a different prompt and model, and press Generate in each one. They all render in parallel.

## What gets saved

For every generation:

```
E:\Innsaei Clips\
  20261218-213045_neon-jellyfish.mov        ← HAP Alpha, keyed, loop-faded, at your canvas size
  sources\20261218-213045_neon-jellyfish.mp4 ← the original from Higgsfield (its links expire after ~7 days)
  cache\20261218-213045_neon-jellyfish.ihap  ← GPU playback cache (raw DXT1), + .ihap.json info
```

The `.mov` is a normal HAP Alpha file. Drag it into any Resolume deck, or convert it to DXV in Alley if you prefer DXV.

**Why HAP Alpha and not DXV3?** No public tool can encode DXV3 with alpha. ffmpeg's DXV encoder only writes DXT1, which has no alpha channel. HAP Alpha plays natively in Resolume with the same GPU decoding, and Alley can turn it into DXV3 if you need that.

**Disk use:** the playback cache is uncompressed GPU texture data, about 1 MB per frame at 1080p (≈150 MB for 5 s at 30 fps). Delete `cache\` files for clips you no longer use. The `.mov` files are much smaller.

## Settings file

`%APPDATA%\Innsaei\InnsaeiGen.json` (it's re-read on each Generate press; the `//` notes below are explanation only, not part of the file):

```json
{
  "maxUsdPerClip": 3.0,     // a generation that costs more than this is refused
  "confirmCost": true,      // false = Generate spends on the first press (the cap still applies)
  "fps": 30,                // frame rate of the conformed loop
  "stillSeconds": 10,       // length of the saved .mov for stills
  "ffmpeg": "", "ffprobe": "",  // full paths if they're not next to the DLL / on PATH
  "saveFolder": "",
  "higgsfieldKey": "dpapi:…"    // written by the plugin
}
```

## Troubleshooting

| Status says | Fix |
|---|---|
| `API key rejected` | Paste `KEY_ID:KEY_SECRET` again (both halves, with the colon). |
| `Not enough API balance` | Top up at console.higgsfield.ai. |
| `ffmpeg not found` / `no HAP encoder` | Put a full ffmpeg build (see Install) next to the DLL. |
| `over your $3.00 cap` | Lower Seconds/Quality, or raise `maxUsdPerClip`. |
| `Blocked by Higgsfield's content filter` | Rephrase the prompt. |
| Dark fringe around the subject | Raise Key threshold a little, or add softness. |

## Build from source

* **Windows, Visual Studio 2022:** `cmake -S . -B build -A x64` then `cmake --build build --config Release` → `build\Release\InnsaeiGen.dll`. CMake fetches the FFGL SDK, pinned to a specific commit.
* **Linux cross-compile:** `./build-mingw.sh` (needs `g++-mingw-w64-x86-64`).
* **Tests (Linux):** `tests/run_tests.sh`. These are unit tests plus full runs against a local mock of the Higgsfield API, with real ffmpeg (price check, cost cap, submit, poll, cancel, content filter, download, HAP conversion, cache playback index).

## Status of this build

Checked here: the core runs on Linux against a mock API with real ffmpeg, and the DLL cross-compiles with the expected `plugMain` export and only Windows system DLLs as dependencies.

**Not yet checked inside Resolume or against the live Higgsfield API.** Please test, on your machine:

1. Does the plugin appear under Sources?
2. Does the API key field clear itself?
3. Does a real generation play in the slot?
4. Are the edges clean? Resolume may want straight instead of premultiplied alpha. If edges look too dark, report it; it's a one-line change.
