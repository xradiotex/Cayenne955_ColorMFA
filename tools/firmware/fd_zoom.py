import os, re, sys
sys.stdout.reconfigure(encoding="utf-8", errors="backslashreplace")
OUT = r"C:\Users\user\AppData\Local\Temp\opencode\decoded"
fd = open(os.path.join(OUT, "fdata_r4.bin"), "rb").read()

def hd(off, n):
    for i in range(off, off + n, 16):
        ch = fd[i:i+16]
        txt = "".join(chr(b) if 32 <= b < 127 else ("\u2588" if 0xC0 <= b <= 0xFF else ".") for b in ch)
        print("%08x  %-48s %s" % (i, " ".join("%02x" % b for b in ch), txt))

for off in [0x564040, 0x564060, 0x5641d0, 0x568fc0, 0x569000, 0x56a180, 0x56a1a0, 0x56a300, 0x56a400, 0x56a500, 0x56a600, 0x56b000]:
    print("### @%x" % off)
    hd(off, 128)

# scan for exact cp1251 words from a broad list built from likely UI labels
words = ["Меню", "Параметры", "Диагностика", "Служебные", "Измерения", "Графика", "Сообщения", "Сервис", "Выход",
         "Данные", "Общие", "Дополнительные", "Уровень", "Мощность", "Разгон", "Приборы", "Выбор", "Читать",
         "Стереть", "Настройки", "Дизайн", "Язык", "Время", "Дата", "Яркость", "Звук", "Экран", "Сброс",
         "Назад", "Да", "Нет", "Фон", "Часы", "Скорость", "Обороты", "Температура", "Напряжение", "Топливо",
         "Расход", "Пробег", "Память", "Профиль", "Сохранить", "Загрузить", "Вкл", "Выкл", "Включить", "Выключить"]
print("=== exact matches")
for w in words:
    pat = w.encode("cp1251")
    offs = [m.start() for m in re.finditer(re.escape(pat), fd)]
    if offs:
        print("  %-20s %s" % (w, [hex(o) for o in offs[:12]]))
