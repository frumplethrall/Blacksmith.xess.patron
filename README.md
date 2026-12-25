# Blacksmith Intel XeSS Patron (`frumplethrall/Blacksmith.xess.patron`)

The **Intel XeSS Patron (`xess.patron`)** translates **Intel XeSS** (`libxess.dll`) and **XeSS Frame Generation** (`libxess_fg.dll`) calls directly onto Apple Silicon **MetalFX** — enabling native Apple Silicon temporal upscaling and frame interpolation in games with XeSS support.

- **Patron Version:** `0.2.1.0` (Minimum Blacksmith SDK: `0.4.2.0`, `sdk_abi = 1`)
- **Provides:** `polish.xess`, `guest.rpc.xess`
- **Requires:** None (Blacksmith Forge Runtime only)
- **Bundled Wine Payloads:** `libxess.dll`, `libxess_fg.dll` (`wine_override = native`)
- **Category:** Upscaling & FrameGen *(Optional)*

---

## How `xess.patron` Works

```mermaid
flowchart LR
    GAME["Windows Game with Intel XeSS\n(libxess.dll · libxess_fg.dll)"]
    ING["Shopkeep Ingress\n(guest.rpc.xess + Vulkan Interop)"]
    XESS["xess.patron (MH_BUNDLE)\nXeSS Quality & Jitter Normalization"]
    FG["Blacksmith Forge Doorways\nforge.polish.v1 (Setup) · forge.frame.v1 (Anvil Execute)"]
    MFX["Apple Silicon MetalFX\n(Temporal Upscaling + Frame Interpolation)"]

    GAME --> ING
    ING --> XESS
    XESS --> FG
    FG --> MFX
```

- **Drop-In Automatic Staging:** At launch, Blacksmith automatically stages both `libxess.dll` and `libxess_fg.dll` into the game's Wine prefix and restores any original DLLs cleanly on exit.

---

## Installing (Players)

- **Recommended (1-Click):** Open [Blacksmith](https://github.com/frumplethrall/Blacksmith) → **03 PATRONS** → install **Intel XeSS Upscaler Patron**.
- **Manual:** Download `xess.patron.zip` from [Releases](https://github.com/frumplethrall/Blacksmith.xess.patron/releases), unzip `xess.patron`, and drop it into `~/Library/Application Support/Blacksmith/Patrons/`.

---

## Building, Auditing & Testing (Developers)

Built strictly against an installed **[Blacksmith SDK](https://github.com/frumplethrall/Blacksmith.sdk)** (`BLACKSMITH_SDK`, default `~/Library/Application Support/Blacksmith/SDK`) + `llvm-mingw`:

```sh
make          # build signed build/xess.patron (MH_BUNDLE + Wine PE DLLs)
make audit    # verify MH_BUNDLE, 1 export, 0 frameworks, 0 globals, PE DLLs, deep codesign
make test     # run XeSS -> MetalFX GPU tests (MTL_DEBUG_LAYER=1)
make release  # stage verified Release Build/Patrons/xess.patron
make install  # install into ~/Library/Application Support/Blacksmith/Patrons/
```

---

## Valid Source & Releases

Ships a verified `blacksmith-source.json` (`kind = "patron"`) stamped with live SHA-256 checksums on every GitHub Release for one-click updates in Blacksmith.
