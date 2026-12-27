"""Только два выбора шага, одинаковые проверки и один поток. Запуск из venv проекта."""
import argparse
import csv
import os
from pathlib import Path
from statistics import median
import struct
import subprocess
import sys
import time

import lz4
import lz4.block
import stride

ROOT = Path(__file__).resolve().parent
OUT = ROOT / "reports"
DATA = sorted((p for p in (ROOT.parent / "data").glob("*/*") if p.is_file()),
              key=lambda p:p.stat().st_size)
from vote_reference import baseline as stride_norm

METHODS = ("divisors", "local")
TRIALS = 4


def accept(probe, d):
    """Тот же предикат для обоих вариантов, без подсчёта подтверждающих окон."""
    pairs = probe.mask(d)
    four = pairs & probe.mask(-d) & probe.mask(2*d)
    flat = probe.mask(-1) & probe.mask(1)
    return 4*four.bit_count() >= 3*pairs.bit_count() and (four & ~flat).bit_count() >= 54


def choose_stride(page, method):
    if len(page) != stride.PAGE:
        return 0
    if method == "divisors":
        d = stride_norm.decide_stride(page)[0]
        if d == 0:
            return 0
        probe = stride.Probe(page, stride.sample(page))
    elif method == "local":
        probe = stride.Probe(page, stride.sample(page))
        hits = probe.histogram()
        d = max(range(2, 33), key=hits.__getitem__)
    else:
        raise ValueError(method)
    return d if accept(probe, d) else 0


def encode(page, method):
    d = choose_stride(page, method)
    payload = lz4.block.compress(stride.shuffle(page,d), mode="fast", acceleration=1, store_size=False)
    return struct.pack("<H",len(payload) | (0x8000 if d else 0)) + (bytes([d]) if d else b"") + payload


def run_native():
    tmp = ROOT / "cache"
    env = dict(os.environ, TMP=str(tmp), TEMP=str(tmp), TMPDIR=str(tmp), OMP_NUM_THREADS="1")
    exe = ROOT / "two_checks.exe"
    subprocess.run(["g++","-std=c++17","-O3","-march=native","-Wall","-Wextra",
                    "two_checks.cpp","-o",str(exe),"-llz4"],cwd=ROOT,env=env,check=True)
    result = subprocess.check_output([exe,*DATA],cwd=ROOT,env=env,text=True)
    (OUT/"two_checks_native.csv").write_text(result, encoding="utf-8")


def run_python():
    # Input pages are resident in memory. Loading and verification are outside the timer.
    assert stride_norm.MIN_SCORE == 0.5
    with (OUT/"two_checks_python.csv").open("w",newline="",encoding="utf-8") as f:
        writer=csv.writer(f)
        writer.writerow("file,method,version,input,packet_bytes,ns1,ns2,ns3,ns4".split(","))
        for k,path in enumerate(DATA):
            pages=[]
            total=path.stat().st_size//stride.PAGE
            n=min(total,128)
            with path.open("rb") as src:
                for i in range(n):
                    src.seek(((2*i+1)*total//(2*n))*stride.PAGE)
                    pages.append(src.read(stride.PAGE))
            times={m:[] for m in METHODS}
            sizes={}
            for m in METHODS:
                for p in pages[:4]:
                    assert stride.decode_page(encode(p,m))==p
            for rep in range(TRIALS):
                for m in (METHODS if (rep+k)%2 else METHODS[::-1]):
                    t=time.perf_counter_ns()
                    size=sum(len(encode(p,m)) for p in pages)
                    elapsed=time.perf_counter_ns()-t
                    times[m].append(elapsed)
                    assert sizes.setdefault(m,size)==size
            for m in METHODS:
                writer.writerow([path.name,m,lz4.library_version_string(),n*stride.PAGE,sizes[m],*times[m]])
            print(path.name,flush=True)


def rows(name):
    with (OUT/name).open(encoding="utf-8") as f:
        return list(csv.DictReader(f))


def speed(group):
    size=sum(int(r["input"]) for r in group)
    durations=[sum(int(r["ns"+str(j)]) for r in group) for j in range(1,TRIALS+1)]
    return size*1e9/2**20/median(durations)


def summarize():
    native=rows("two_checks_native.csv")
    python=rows("two_checks_python.csv")
    prev={r["file"]:r for r in rows("hybrid.csv") if r["stage"]=="background"}
    assert len(native)==len(python)==len(DATA)*2
    for r in native:
        original=prev[r["file"]]
        for field in ("pages","base","oracle","input"):
            assert r[field]==original[field], (field, r["file"])
        if r["method"]=="divisors":
            assert r["payload"]==original["bytes"]
            for field in ("transforms","bad","cost"):
                assert r[field]==original[field], (field,r["file"])
    names=sorted(p.name for p in DATA)
    with (OUT/"two_checks.csv").open("w",newline="",encoding="utf-8-sig") as f:
        writer=csv.writer(f)
        writer.writerow(["group","method","input","pages","lz4_packets","packets","net_savings",
                         "gain_pp","oracle_share_raw_pct","bad_pages","bad_payload_cost","shuffled",
                         "smaller_files","same_files","larger_files","native_MiB_s","python_sample_MiB_s","bad_pages_net","bad_cost_net"])
        for name in ["ALL","WITHOUT_DATASTORE",*names]:
            files=set(names) if name=="ALL" else set(names)-{"datastore"} if name=="WITHOUT_DATASTORE" else {name}
            for m in METHODS:
                selected=[r for r in native if r["method"]==m and r["file"] in files]
                sample=[r for r in python if r["method"]==m and r["file"] in files]
                assert len(selected)==len(sample)==len(files)
                def total(field):
                    return sum(int(r[field]) for r in selected)
                base=total("base")+2*total("pages")
                saved=base-total("packet_bytes")
                available=total("base")-total("oracle")
                net=[int(r["base"])-int(r["payload"])-int(r["transforms"]) for r in selected]
                assert sum(net)==saved
                writer.writerow([name,m,total("input"),total("pages"),base,total("packet_bytes"),saved,
                    round(100*saved/total("input"),6),
                    round(100*(total("base")-total("payload"))/available,5) if available else "",
                    total("bad"),total("cost"),total("transforms"),
                    sum(x>0 for x in net),net.count(0),sum(x<0 for x in net),
                    round(speed(selected),3),round(speed(sample),3),
                    total("transforms")-total("wins"),total("cost")+total("transforms")-total("wins")])

    write_report()


def write_report():
    with (OUT/"two_checks.csv").open(encoding="utf-8-sig") as src:
        data = {(r["group"], r["method"]): r for r in csv.DictReader(src)}
    def pair(group):
        return [data[group,m] for m in METHODS]
    def num(value, sign=False):
        return format(int(value), "+,d" if sign else ",d").replace(",", " ").replace("-", "−")
    def dec(value, digits=2):
        return f"{float(value):.{digits}f}".replace(".", ",").replace("-", "−")
    def share(r):
        value=r["oracle_share_raw_pct"]
        return dec(value)+"%" if value!="" else "—"
    def label(group):
        return {"ALL":"Все файлы","WITHOUT_DATASTORE":"Без datastore"}.get(group,group)
    groups=["ALL","WITHOUT_DATASTORE","datastore"]
    names=sorted(p.name for p in DATA)
    diff={n:int(pair(n)[1]["net_savings"])-int(pair(n)[0]["net_savings"]) for n in names}
    a,b=pair("ALL")
    lines=[
        "# Два способа выбора шага с одинаковыми проверками",
        "",
        f'В корпусе {len(names)} файл, {num(a["input"])} Б и {num(a["pages"])} страниц с учётом хвостов. '
        f'По размеру результата делители выиграли у локального поиска на {sum(d<0 for d in diff.values())} файлах, '
        f'локальный поиск выиграл на {sum(d>0 for d in diff.values())}. В {sum(d==0 for d in diff.values())} случаях размеры равны.',
        "",
        "## Итог по объёму данных",
        "",
        "| Данные | Выбор шага | Экономия к LZ4, Б | Прирост, п. п. | Доля выигрыша Oracle | Страниц с shuffle | Из них убыточных | Потери на них, Б |",
        "|---|---|---:|---:|---:|---:|---:|---:|",
    ]
    for group in groups:
        for method,r in zip(("Делители","Локальный"),pair(group)):
            lines.append(f'| {label(group)} | {method} | {num(r["net_savings"])} | {dec(r["gain_pp"],4)} | {share(r)} | '
                         f'{num(r["shuffled"])} | {num(r["bad_pages_net"])} | {num(r["bad_cost_net"])} |')
    lines.extend(["","Экономия равна размеру LZ4 минус размер результата. В обоих форматах на длину отведено 2 байта на страницу. "
                  "После перестановки добавляется 1 байт на шаг. Прирост в процентных пунктах равен экономии, делённой на исходный размер и умноженной на 100. "
                  "Убыточной считается страница, которая с учётом шага стала больше.",
                  "",
                  "Доля выигрыша Oracle показывает, сколько доступной экономии получено без заголовков. "
                  "Это отношение суммарной экономии метода к суммарной экономии Oracle. "
                  "Oracle берёт наименьший размер LZ4 для каждой страницы среди исходного порядка и шагов 2–32, включая хвосты. "
                  "Оба рабочих варианта оставляют неполные страницы в исходном порядке.",
                  "","## Сравнение по файлам","","Файлы отсортированы по разнице в байтах между методами. "
                  "Положительное значение в столбце разницы означает преимущество локального поиска. "
                  "Все скорости в этой таблице измерены в C++ в один поток и указаны в МиБ/с.",
                  "",
                  "| Файл | Экономия делителей, Б | Экономия локального, Б | Разница, Б | Убыточных у делителей | Убыточных у локального | Скорость делителей | Скорость локального |",
                  "|---|---:|---:|---:|---:|---:|---:|---:|"])
    for name in sorted(names,key=lambda n:-diff[n]):
        d,l=pair(name)
        lines.append(f'| `{name}` | {num(d["net_savings"])} | {num(l["net_savings"])} | {num(diff[name], bool(diff[name]))} | '
                     f'{num(d["bad_pages_net"])} | {num(l["bad_pages_net"])} | {dec(d["native_MiB_s"],1)} | {dec(l["native_MiB_s"],1)} |')
    lines.extend(["","## Скорость в один поток, МиБ/с","",
                  "| Данные | Делители C++ | Локальный C++ | Делители Python | Локальный Python |",
                  "|---|---:|---:|---:|---:|"])
    for group in groups:
        d,l=pair(group)
        lines.append(f'| {label(group)} | {dec(d["native_MiB_s"])} | {dec(l["native_MiB_s"])} | '
                     f'{dec(d["python_sample_MiB_s"])} | {dec(l["python_sample_MiB_s"])} |')
    lines.extend(["", "## Условия сравнения", "",
        "- **Делители.** В Python вызывается исходная `stride_norm.decide_stride`. На 192 позициях равные байты дают голоса делителям расстояния. "
        "Порог нормированной оценки 0,5 сохранён. C++ считает эквивалентные голоса по остатку позиции и значению байта.",
        "- **Локальный поиск.** На 256 позициях выбирается шаг от 2 до 32 с максимальным числом совпадений `x[i] = x[i+d]`. "
        "При равенстве оценок оба метода берут меньший шаг.",
        "- **Две проверки.** Для предложенного шага хотя бы 75% совпавших пар должны входить в четвёрки равных байтов на позициях `i−d, i, i+d, i+2d`. "
        "Минимум 54 такие четвёрки из 256 опорных позиций должны остаться после исключения позиций, где `x[i−1] = x[i] = x[i+1]`. "
        "У обоих методов проверки используют одни и те же 8 участков по 32 позиции. Пороги взяты из прежнего режима `background`. "
        "При отказе страница сжимается без перестановки. Второй кандидат не рассматривается.",
        "- **Замер.** Время включает выбор, проверки, перестановку при её применении, один вызов LZ4 fast с acceleration 1 и запись заголовка. "
        "Порядок методов чередуется. Скорость равна объёму входа, делённому на медиану суммарного времени четырёх проходов. "
        "Чтение с диска, сверка с Oracle и проверка распаковки исключены.",
        f'- **Охват.** Размеры и основные скорости получены в C++ на всём корпусе с LZ4 {rows("two_checks_native.csv")[0]["version"]}. '
        f'В Python с LZ4 {rows("two_checks_python.csv")[0]["version"]} измерена скорость на 128 равномерно выбранных полных страницах из каждого файла. '
        "У каждого файла в выборке одинаковый вес.",
        "", "[Сводный CSV](two_checks.csv) · [Четыре прохода C++](two_checks_native.csv) · [Четыре прохода Python](two_checks_python.csv)",""])
    (OUT/"two_checks.md").write_text("\n".join(lines),encoding="utf-8")


if __name__=="__main__":
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--reuse-native",action="store_true",help="Использовать готовый two_checks_native.csv")
    args=ap.parse_args()
    OUT.mkdir(exist_ok=True)
    if not args.reuse_native:
        run_native()
    run_python()
    summarize()
