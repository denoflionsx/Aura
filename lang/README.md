# Languages

`game.json` and `ui.json` list Aura's own menu strings. Run `python tools/gen_lang.py` to update the English templates. Edit their French, German, Italian and Spanish translations in the language folders.

Setup generates `LANG/<id>/retail.json` from regional discs inside `base.zip`. US English lives in the game sources. Keep generated catalogs out of this directory. See [translations](../docs/translations.md) for imports and mods.
