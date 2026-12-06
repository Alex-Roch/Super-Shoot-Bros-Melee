# content/

The game's own maps, characters, weapons, sounds and menu/HUD art, laid
out exactly as the game loads them (`maps/`, `models/players/<name>/`,
`textures/`, `scripts/`, `levelshots/`, `menu/`, `hud/`, ...).

```bash
make content
```

compiles the maps and packs the shippable files into
`build/content/zz-newgame-content.pk3`, then checks them. Source files
(`.map`, `.blend`, `.xcf`, `.psd`, `.ase`, notes like this one) can sit
beside the assets; they are not packed.

Only original art, or art whose licence allows shipping it, belongs here.

The full guide, with paths, budgets and templates: `docs/CONTENT.md`.
