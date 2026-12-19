# Translators

Below is a list of translator credits for languages with known contributors.
Official UI language support is determined by the YAML files in
`lib/I18n/translations/`; see [i18n.md](./i18n.md) for the current supported
language list.

## How to translate Flyleaf strings

Translations live in `lib/I18n/translations/`, one YAML file per language.
`english.yaml` is the reference.

1. List the keys your language is missing:

   ```
   python3 scripts/check_translation_keys.py spanish
   ```

   The argument can be a file stem, a file name or a path. Without one, every
   translation is checked. A complete language prints nothing. Extra keys are
   ones English no longer defines; the build ignores them.
2. Add each missing line as `STR_KEY: "value"`, using the same key name.
3. Keep format placeholders such as `%s` and `%d` in the same order as
   English. Keep leading and trailing spaces in values, since callers join them
   to numbers and names.
4. Escape `\\`, `\"` and `\n` as described in [i18n.md](./i18n.md), then build
   the firmware (`pio run -e sticky`) to check the strings.

## Contributing

If you'd like to add your name to this list, please open a PR adding yourself and your Github link. Thank you!

## French
- [Spigaw](https://github.com/Spigaw)
- [CaptainFrito](https://github.com/CaptainFrito)

## German
- [DavidOrtmann](https://github.com/DavidOrtmann)

## Czech
- [brbla](https://github.com/brbla)

## Portuguese (Brazil)
- [yagofarias](https://github.com/yagofarias)
- [Rodrigo-Matsuura](https://github.com/Rodrigo-Matsuura)

## Portuguese (Portugal)
- [victordomingos](https://github.com/victordomingos)

## Italian
- [andreaturchet](https://github.com/andreaturchet)
- [fragolinux](https://github.com/fragolinux)
- [alan0ford](https://github.com/alan0ford)

## Russian
- [madebyKir](https://github.com/madebyKir)
- [mrtnvgr](https://github.com/mrtnvgr)

## Spanish
- [yeyeto2788](https://github.com/yeyeto2788)
- [Skrzakk](https://github.com/Skrzakk)
- [pablohc](https://github.com/pablohc)
- [DaniPhii](https://github.com/DaniPhii)
- [lpla](https://github.com/lpla)

## Swedish
- [dawiik](https://github.com/dawiik)
- [steka](https://github.com/steka)

## Romanian
- [ariel-lindemann](https://github.com/ariel-lindemann)

## Catalan
- [angeldenom](https://github.com/angeldenom)
- [lpla](https://github.com/lpla)

## Finnish
- [plahteenlahti](https://github.com/plahteenlahti)

## Ukrainian
- [mirus-ua](https://github.com/mirus-ua)
- [KymAndriy](https://github.com/KymAndriy)

## Belarusian
- [Dexif](https://github.com/dexif)

## Danish
- [hajisan](https://github.com/hajisan)

## Polish
- [marczykm](https://github.com/marczykm)
