# Character packs

Use **+ Pack → Export selected character** to create a single .bbpack. Importing copies the validated character into the application data directory. Duplicate names are rejected. The launcher requires a .bbpack when no characters are installed.

For authoring, see [the toolkit](Characters/README.md) and [manifest template](Template/pack.json). Each directory contains pack.json with version 1, 28 ordered poses and at least one named skin. Map pose IDs to local transparent PNGs through frames. Missing poses must resolve through fallback IDs to an existing frame. Use consistent scale, palette and ground line. An optional numeric scale between 0.5 and 1.5 adjusts the skin uniformly.

A stand path ending in 0.png can have sibling Dab, Ease and Center PNGs with the same prefix. Optional footwork sequences enable extended dances. See [native notes](native/README.md) for ordering. Load existing authoring folders with **+ Pack → Load existing folder**. Linked folders must stay in place.
