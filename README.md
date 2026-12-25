# Blacksmith Intel XeSS Patron (`frumplethrall/Blacksmith.xess.patron`)

[![Latest Release](https://img.shields.io/github/v/release/frumplethrall/Blacksmith.xess.patron?display_name=tag&label=Release)](https://github.com/frumplethrall/Blacksmith.xess.patron/releases/latest)

**Blacksmith Intel XeSS Patron (`xess.patron`)** translates Intel XeSS (`libxess.dll`) and XeSS Frame Generation (`libxess_fg.dll`) calls directly onto Apple Silicon **MetalFX** temporal upscaling and frame interpolation through [Blacksmith Forge](https://github.com/frumplethrall/Blacksmith.forge).

Built strictly against the [Blacksmith SDK](https://github.com/frumplethrall/Blacksmith.sdk) as a clean-room ABI translation layer, `xess.patron` bundles ARM64EC and x64 `libxess.dll` and `libxess_fg.dll` Wine guest shims that stage atomically into a game prefix at launch and unwind cleanly on exit.

- **Capabilities Provided:** `polish.xess`, `guest.rpc.xess`
- **Dependencies:** Standalone (requires no other Patron)
- **License:** [MIT License](LICENSE)

---

## How It Works

```mermaid
flowchart LR
    Game["Windows Game with Intel XeSS\n(libxess.dll · libxess_fg.dll)"]
    Ing["Shopkeep Ingress\n(Guest XeSS Channel & Vulkan Interop)"]
    XeSS["xess.patron (MH_BUNDLE)\nQuality & Jitter Normalization"]
    Forge["Blacksmith Forge\nCore Polish Config & Anvil GPU Timeline"]
    MFX["Apple Silicon MetalFX\n(Temporal Upscaling & Frame Interpolation)"]

    Game --> Ing
    Ing --> XeSS
    XeSS --> Forge
    Forge --> MFX
```

- **Timeline-Locked Execution:** Configures MetalFX scalers through Forge's polish doorway and schedules every upscale and frame-interpolation pass onto Anvil's GPU timeline so resource barriers stay synchronized with surrounding render passes.
- **Atomic Prefix Staging:** Stages both `libxess.dll` and `libxess_fg.dll` into the game prefix automatically at launch and restores any original files cleanly on exit.
- **Clean-Room Implementation:** Contains zero Intel XeSS SDK source code or binaries—implementing only the public guest C ABI boundary over Blacksmith's Wine Patron bridge.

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
