# Скрипты исследования `.fcode` / `.fdata` (ColorMFA)

Черновые скрипты, которыми исследовался формат оригинальной прошивки ColorMFA на демо-наборе Sharan (`_sharan_code_.fcode`, `_sharan_flash_.fdata`). Подробное описание формата и результатов — в [`../../docs/FIRMWARE_FORMAT.md`](../../docs/FIRMWARE_FORMAT.md).

Скрипты сохранены в том виде, в котором использовались при исследовании: пути к исходникам и раскодированным файлам захардкожены на `C:\Users\user\AppData\Local\Temp\opencode\...` (`sharan` — исходные файлы, `decoded` — результаты `decode_try.py`). При работе в версии 2.0.0 их следует параметризовать.

## Порядок запуска

1. `decode_try.py` — читает `sharan\_sharan_code_.fcode` и `sharan\_sharan_flash_.fdata`, снимает `ror8(~b, r)` (`r=3` для кода, `r=4` для fdata) и сохраняет в `decoded\` файлы `code1.bin`, `code2.bin`, `fdata_r3.bin`, `fdata_r4.bin`.
2. `inspect_fw.py`, `strings_fw.py`, `an2.py`, `analyze2.py` — заголовки, энтропия, строки, поиск сигнатур.
3. `fd_walk2.py` — обход записей `fdata_r4.bin` (20-байтовые заголовки, полезная нагрузка, выравнивание).
4. `fd_headers.py`, `fd_recs.py` — поиск всех кандидатов-заголовков и вхождений `58 0E 00 00`.
5. `fd_hdr.py`, `fd_sample.py`, `fd_zoom.py`, `fd_cyr.py`, `fd_cyr2.py`, `fd_text.py` — hex-дампы записей и области строк.
6. `find_ptrs.py`, `an_code.py` — поиск указателей на fdata в коде и дизассемблирование Thumb-блока `code2.bin`.

## Статус

- Контейнеры `.fcode` и `.fdata`, первое преобразование `ror8(~b, r)` и заголовки записей `.fdata` определены.
- Алгоритм распаковки payload'ов записей `.fdata` **не определён** — задача версии 2.0.0.
- Декодированные бинарники рядом не хранятся (воспроизводятся `decode_try.py`).
