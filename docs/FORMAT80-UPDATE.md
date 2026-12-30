# Input layouts in Format 80

The frozen executable lists 251 software pixel formats. Its second column describes an internal layout family. Archive signatures depend on geometry as well. Use --info to inspect an archive.

| Family | Representation |
|---|---|
| QB016 | Byte components |
| QQ016 | Ten-bit components |
| QD016 | Grayscale depth |
| QW016 | Wider words |
| QS016 | Storage rows |

The benchmark covers six native layouts. A listed format can still fail if the input size, decoder or dimensions are unsuitable. Preserve packing, byte order and pixel-format spelling when restoring raw files.

[Full CSV inventory](evidence/formats.csv) · [Archive reference](FORMAT_CURRENT.md)
