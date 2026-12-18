# Portable skin packs

`Packs.load(_:)` reads `pack.json` from a pack directory and returns skins in manifest order. The loader requires version 1, 28 uniquely identified poses, at least one uniquely identified skin, safe relative asset paths, and readable nonzero-size images. A missing skin frame is allowed only when its pose declares a fallback; fallback chains resolve within the same skin and cycles are rejected. IDs use ASCII letters, digits, `.`, `_`, and `-` (first character alphanumeric). Symlink-resolved assets must remain inside the pack directory. All resolved frames are returned in pose-array order, preserving alignment across skins.

## Schema example

```json
{
  "version": 1,
  "poses": [
    { "id": "idle" },
    { "id": "step-left", "fallback": "idle" }
  ],
  "skins": [
    {
      "id": "default",
      "name": "Default",
      "frames": {
        "idle": "images/idle.png",
        "step-left": "images/left.png"
      }
    }
  ]
}
```

The example abbreviates `poses`: production manifests must list exactly 28 distinct poses. `fallback` is optional. A skin may omit a pose only if that pose has a fallback; the referenced fallback pose must exist and ultimately resolve to a frame present in that same skin.

## Art and provider-neutral agent guide

Use original art that you created or have explicit permission to distribute. Do not copy characters, sprites, logos, or distinctive designs from existing games, films, comics, or other protected works. Do not trace or use a reference image as a generation input unless its license permits that use. Avoid prompts that name copyrighted characters, franchises, or living artists; describe the desired visual qualities generically and create a distinct design. Keep source files and document provenance/license and any provider terms relevant to the assets. Review every output for accidental resemblance, artifacts, transparency, consistent scale, aligned ground plane, and pose readability. Generate 28 discrete, compositionally aligned poses; preserve transparent backgrounds and equal canvas dimensions. If art is not clearly original or rights are uncertain, do not include or distribute it.

Run the standalone macOS checks with `bash tests.sh`; this compiles `Pack.swift` and its fixture-based test harness without changing the app build.
