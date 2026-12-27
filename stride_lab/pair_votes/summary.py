"""Cross-check cached sizes against actual compression and export comparison tables."""
from pathlib import Path
import csv
from statistics import median

HERE=Path(__file__).resolve().parent
def read(name):
    with (HERE/name).open(encoding="utf-8-sig",newline="") as src:
        return list(csv.DictReader(src))

old = {r["group"]:r for r in read("../reports/two_checks.csv") if r["method"]=="divisors"}
explore = read("results.csv")
actual = read("check.csv")
timed = read("timing.csv")
pytimed = read("python_timing.csv")
main = ["original","conf_lb","double_penalty"]
files = sorted({x["file"] for x in actual})
assert len(files)==31
def indexed(data,keys):
    m={tuple(x[k] for k in keys):x for x in data}
    assert len(m)==len(data)
    return m

cached = indexed(explore,["file","method"])
test = indexed(actual,["file","method","offset"])
assert len(test)==31*2*8
for (file,mode,shift),r in test.items():
    if shift=="0" and (file,mode) in cached:
        z=cached[file,mode]
        for k in ["bytes","pages","saved","selected","bad","cost","added","added_bad","removed","changed"]:
            assert z[k]==r[k], (file,mode,k,z[k],r[k])
    if shift=="0" and mode=="original":
        for key,prev in [("saved","net_savings"),("bad","bad_pages_net"),("cost","bad_cost_net")]:
            assert r[key]==old[file][prev]
for data in [timed,pytimed]:
    assert set(indexed(data,["file","method"]))=={(f,m) for f in files for m in main}
for x in timed:
    r=test[x["file"],x["method"],"0"]
    assert x["bytes"]==r["bytes"]
    assert int(x["packet_bytes"])==int(r["base"])+2*int(r["pages"])-int(r["saved"])

def speed(records,mode):
    group=[r for r in records if r["method"]==mode]
    ts=[sum(int(r["ns"+str(i)]) for r in group) for i in [1,2,3]]
    return sum(int(r["bytes"]) for r in group)*1e9/2**20/median(ts)

def num(x):
    return f"{int(x):,}".replace(","," ").replace("-","−")

def dec(x,digits=3):
    return f"{x:.{digits}f}".replace(".",",").replace("-","−")

def stats(data):
    out={k:sum(int(r[k]) for r in data) for k in ["bytes","saved","selected","bad","cost"]}
    out["pp"]=100*out["saved"]/out["bytes"]
    out["negative"]=" ".join(sorted(x["file"] for x in data if int(x["saved"])<0))
    return out

names={"original":"Исходный","threshold_only":"Только порог, k = 0,5","conf":"Только ранжирование, k = 0,5",
       "half_penalty":"k = 0,25","conf_lb":"k = 0,5","double_penalty":"k = 1",
       "quarter":"Общий порог 0,25","inside":"Только внутренние пары","split16":"Разделение по шагу 16",
       "weak_cross":"Слабые внешние голоса","lb_agree":"Совпадение победителей",
       "lb_scale":"Разность долей","b_scale":"Разность и четвёрки до shuffle"}
lines=["# Голосование за делители на 31 файле","",
       "Знак экономии показывает изменение относительно LZ4 fast с acceleration 1. Положительные значения означают уменьшение размера. "
       "На страницу сохраняется 2 байта длины, на переставленную страницу добавляется 1 байт шага. "
       "В столбец потерь входит только сумма увеличений на убыточных страницах. Общая экономия уже учитывает эти потери.",""]
cols=["bytes","saved","selected","bad","cost","pp","negative"]
with (HERE/"summary.csv").open("w",encoding="utf-8-sig",newline="") as f:
    writer=csv.writer(f)
    writer.writerow(["offset","group","method",*cols])
    for offset in ["0","2048"]:
        lines += ["## "+("Обычные границы страниц" if offset=="0" else "Первый блок 2 КиБ, далее блоки по 4 КиБ"),"",
                  "| Голосование | Экономия, Б | Прирост, п. п. | Без datastore, Б | Убыточных страниц | Потери, Б | Убыточные файлы |",
                  "|---|---:|---:|---:|---:|---:|---|"]
        modes=list(dict.fromkeys([r["method"] for r in actual]+([r["method"] for r in explore] if offset=="0" else [])))
        show=["original","conf_lb","double_penalty","split16","weak_cross","lb_agree","lb_scale","b_scale"]
        if offset=="0":
            show=["original","threshold_only","conf","half_penalty","conf_lb","double_penalty","quarter","inside",*show[3:]]
        for m in dict.fromkeys(show+modes):
            table=[test[f,m,offset] if (f,m,offset) in test else cached[f,m] for f in files]
            all_stats=stats(table)
            rest=stats([r for r in table if r["file"]!="datastore"])
            for group,row in [("ALL",all_stats),("WITHOUT_DATASTORE",rest)]:
                writer.writerow([offset,group,m,*[row[k] for k in cols]])
            if m in show:
                r=all_stats
                lines.append(f'| {names[m]} | {num(r["saved"])} | {dec(r["pp"],5)} | {num(rest["saved"])} | '
                             f'{num(r["bad"])} | {num(r["cost"])} | {r["negative"] or "—"} |')
        lines+=[""]
lines+=["## Однопоточное сжатие","",
        "| Метод | C++ на всём корпусе, МиБ/с | Python на 3 968 страницах, МиБ/с |",
        "|---|---:|---:|"]
for m in main:
    lines.append(f'| {names[m]} | {dec(speed(timed,m),2)} | {dec(speed(pytimed,m),2)} |')
lines+=["",f'C++ использует LZ4 {timed[0]["version"]}, Python использует LZ4 {pytimed[0]["version"]}. '
        "Время включает поиск, обе проверки, перестановку при необходимости, один вызов LZ4 и запись заголовка. "
        "Скорость равна размеру входных данных, делённому на медиану суммарного времени трёх проходов. "
        "Порядок чередуется, чтение файлов и проверка распаковки проходят отдельно. В Python от каждого файла взято 128 страниц.","",
        "## По файлам на исходной нарезке","",
        "Прирост указан в процентных пунктах относительно LZ4. Последние три столбца показывают влияние k = 1. "
        "Положительная разница означает экономию относительно исходного голосования.","",
        "| Файл | Исходный | k = 0,5 | k = 1 | Разница, Б | Убыточных раньше | Убыточных теперь |",
        "|---|---:|---:|---:|---:|---:|---:|"]
for name in files:
    a,b,c=[stats([test[name,m,"0"]]) for m in main]
    lines.append(f'| {name} | {dec(a["pp"],5)} | {dec(b["pp"],5)} | {dec(c["pp"],5)} | '
                 f'{num(c["saved"]-a["saved"])} | {num(a["bad"])} | {num(c["bad"])} |')
lines += ["","[Методика и ограничения](README.md) · [Сводка CSV](summary.csv) · [Обе нарезки по файлам](check.csv)",""]
(HERE/"RESULTS.md").write_text("\n".join(lines),encoding="utf-8")
print("Checked",len(test),"rows and",len(timed),"full-corpus timings")
