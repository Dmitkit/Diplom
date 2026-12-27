"""Build a per-file index and page reports from the recorded measurements."""
from collections import defaultdict
import csv
from cases import HERE,read

def integer(x):
    return f"{int(x):,}".replace(","," ").replace("-","−")

def pct(v, digits=1):
    return f"{v*100:.{digits}f}".replace(".",",")+"%"

def typed(row):
    def parse(x):
        if not x or "|" in x:return x
        try:return int(x)
        except ValueError:
            try:return float(x)
            except ValueError:return x
    return {k:parse(v) for k,v in row.items()}

def group(name):
    result=defaultdict(list)
    for r in read(name+".csv"):
        result[r["file"]].append(typed(r))
    return result

stages=group('stages')
steps=group('strides')
periods=group('periods')
votes=group('votes')
notes={f:(o,i) for f,o,i in [line.split("\t") for line in (HERE/"notes.tsv").read_text(encoding="utf-8").splitlines()]}
previous={r["group"]:typed(r) for r in read("../reports/two_checks.csv") if r["method"]=="divisors"}
assert set(stages)==set(steps)==set(notes)==set(votes) and len(notes)==31
details=HERE/"files"
details.mkdir(exist_ok=True)
reason={"tail":"Неполный блок","low":"Порог 0,5","fraction":"Доля четвёрок ниже 75%","count":"Меньше 54 четвёрок до удаления фона",
        "flat":"После вычитания фона осталось меньше 54","harm":"Перестановка ухудшила размер","wrong":"Выбран менее выгодный шаг","exact":"Достигнут Oracle"}

def fmtchoices(x):
    return str(x).replace("|"," или ")

def example(records):
    a=records[0]
    full=a["n"]==4096
    winner=max(records,key=lambda r:r["score"]) if full else None
    d=a["applied"]
    bys={x["s"]:x for x in records}
    sizes={0:a["lz4"],**{x["s"]:x["size"] for x in records}}
    optimum=min(sizes.values())
    assert fmtchoices(a["choices"])==" или ".join(str(s) for s,v in sizes.items() if v==optimum)
    kind={"primary":"основной пример","secondary":"другая причина","extra":"детальный пример","control":"контроль"}[a["kind"]]
    title=f'### № {a["page"]} · {kind}'
    if not full:why=f'Неполный блок из {integer(a["n"])} Б пропущен по правилу формата.'
    elif winner["score"]<.5:why=f'Победитель {winner["s"]} получил {pct(winner["score"],2)}. Это ниже 50%.'
    elif 4*winner["R"]<3*winner["H"]:why=f'У победителя {winner["s"]} только {winner["R"]} из {winner["H"]} пар продолжаются до четвёрки.'
    elif winner["R"]<54:why=f'У победителя {winner["s"]} ещё до вычитания фона меньше 54 четвёрок.'
    elif winner["E"]<54:why=f'У победителя {winner["s"]} после удаления фона осталось {winner["E"]} из {winner["R"]} четвёрок. Нужно 54.'
    elif sizes[d]>sizes[0]:why=f'Шаг {d} прошёл обе проверки, но увеличил размер на {integer(sizes[d]-sizes[0])} Б.'
    elif sizes[d]>optimum:why=f'Шаг {d} прошёл обе проверки, но есть более выгодная перестановка.'
    else:why='Решение даёт минимальный размер.'
    parts=[title,"",f'Победитель голосования **{winner["s"] if full else "—"}**, применён **{d}**, Oracle **{fmtchoices(a["choices"])}**. '
           f'Исходный порядок {integer(a["lz4"])} Б, результат {integer(sizes[d])} Б, Oracle {integer(optimum)} Б. '
           f'Разница **{integer(sizes[d]-optimum)} Б**.',"",why,""]
    if not full:return parts
    shown=[winner]+[x for x in records if x["oracle"] and x!=winner]
    parts+=["| Шаг | Внутри трёх участков | Между | Всего | Оценка | H | R | E | Размер, Б |",
            "|---:|---:|---:|---:|---:|---:|---:|---:|---:|"]
    for x in shown:
        parts+=[f'| {x["s"]} | {x["w1"]+x["w2"]+x["w3"]}/{3*x["per_region"]} | {x["cross"]}/{x["cross_n"]} | {x["votes"]}/{x["N"]} | '
                f'{pct(x["score"],2)} | {x["H"]} | {x["R"]} | {x["E"]} | {integer(x["size"])} |']
    parts+=["","| Шаг | Участок 1 | Участок 2 | Участок 3 | Через s | Через 2s | Через 3s | Через 4s |",
            "|---:|---:|---:|---:|---:|---:|---:|---:|"]
    for x in shown:
        parts.append("| "+str(x["s"])+" | "+" | ".join([f'{x["w"+str(i)]}/{x["per_region"]}' for i in [1,2,3]]+[pct(x["lag"+str(i)]) for i in [1,2,3,4]])+" |")
    parts.append("")
    return parts

def document(f):
    ss=stages[f]
    total=lambda key:sum(r[key] for r in ss)
    actual=total("actual")
    oracle=total("oracle")
    gap=oracle-actual
    assert (total("pages"),actual,total("harm"),total("cost"))==tuple(previous[f][s] for s in ("pages","net_savings","bad_pages_net","bad_cost_net"))
    assert total("skip_loss")+total("step_loss")+total("cost")==gap
    assert sum(r["pages"] for r in steps[f])==total("pages")
    assert sum(r["oracle"] for r in steps[f])==oracle
    assert sum(r["applied_saved"] for r in steps[f])==actual
    assert sum(r["pages"] for r in periods[f])==total("available")-sum(r["available"] for r in ss if r["stage"]=="tail")
    ordered=sorted((r for r in steps[f] if r["pages"] or r["applied"]),key=lambda x:-x["pages"])
    active=[r for r in ordered if r["stride"] and r["pages"]]
    pp=100*gap/total("bytes")
    popular=", ".join(f'{r["stride"]} × {integer(r["pages"])}' for r in active[:3]) or "только 0"
    obs,idea=notes[f]
    cards=defaultdict(list)
    for r in votes[f]:cards[r["page"]].append(r)
    first=next(iter(cards))
    a=cards[first][0]
    win=max(cards[first],key=lambda r:r["score"])["s"]
    main_row=f'| [{f}](files/{f}.md) | {integer(actual)} | {integer(oracle)} | {integer(gap)} | {pp:.5f} | {popular} | {first} · {win} → {a["applied"]} → {fmtchoices(a["choices"])} |'
    main_row=main_row.replace(f"{pp:.5f}",f"{pp:.5f}".replace(".",","))
    parts=[f"# {f}","", "[Все датасеты и определения](../README.md)","",obs,"",f"**Идея для проверки.** {idea}","",
        "## Цена решений","",
        f'Здесь {integer(total("pages"))} страниц. Oracle выигрывает у исходного порядка на {integer(total("available"))}, алгоритм применяет shuffle на {integer(total("used"))}. '
        f'На {integer(total("harm"))} размер ухудшается.',"",
        "| Показатель | Байты |","|---|---:|"]
    for title,val in [("Экономия алгоритма к LZ4",actual),("Доступная экономия Oracle",oracle),("Разрыв",gap),
          ("Из него пропущена выгодная перестановка",total("skip_loss")),("Из него недобрано на применённых шагах",total("step_loss")),
          ("Из него прямые потери из-за увеличения размера",total("cost"))]:
        parts.append(f"| {title} | {integer(val)} |")
    parts+=["","## Где остановился реальный выбор","",
            "Каждая страница отнесена к первой причине. На следующих этапах могли быть и другие препятствия.","",
            "| Решение | Страниц | Из них с отставанием | Разрыв, Б |","|---|---:|---:|---:|"]
    for r in sorted(ss,key=lambda r:r["actual"]-r["oracle"]):
        if r["pages"]:parts.append(f'| {reason[r["stage"]]} | {integer(r["pages"])} | {integer(r["missed"])} | {integer(r["oracle"]-r["actual"])} |')
    parts+=["","## Какие ограничения мешают","",
        "Вторая строка показывает реальный эффект снятия одного порога. Ниже приведены независимые оценки сверху. Для них можно идеально выбирать между допустимыми шагами и исходным порядком на каждой полной странице. Разницы между этими пределами нельзя складывать.","",
        "| Условия | Экономия к LZ4, Б |","|---|---:|"]
    for k,title in [("actual","Текущее решение"),("no_threshold","Тот же победитель и две проверки, без порога 0,5"),
        ("top","Идеальный выбор между победителем и отказом без ограничений"),("both","Любой шаг с оценкой ≥ 0,5 и двумя проверками"),
        ("thresh","Любой шаг с оценкой ≥ 0,5 без двух проверок"),("checks","Любой шаг с двумя проверками без порога"),
        ("preflat","То же, но 54 четвёрки считаются до вычитания фона"),("chain","Только доля четвёрок ≥ 75%"),
        ("full","Все шаги на полных страницах"),("oracle","Oracle с учётом хвоста")]:
        parts.append(f"| {title} | {integer(total(k))} |")
    parts+=["",f'Снятие порога при сохранении проверок меняет экономию на {integer(total("no_threshold")-actual)} Б. '
            f'Убыточных страниц стало бы {integer(total("no_threshold_bad"))}, потери на них {integer(total("no_threshold_cost"))} Б.',"",
            "## Распределение шагов","",
            "Первые четыре числовых столбца описывают выбор Oracle. Два последних относятся к фактически выбранному алгоритмом шагу на его собственном наборе страниц.","",
            "| Шаг | Страниц Oracle | Из них ничьих | Экономия Oracle, Б | Разрыв на этих страницах, Б | Применено | Из них убыточных |",
            "|---:|---:|---:|---:|---:|---:|---:|"]
    for r in ordered:
        parts.append("| "+" | ".join(integer(r[k]) for k in ["stride","pages","ties","oracle","gap","applied","applied_bad"])+" |")
    if periods[f]:
        parts+=["","## Структура на полных страницах","",
            "Группы образованы по первому оптимальному шагу Oracle. Внутренние и внешние доли относятся к трём участкам. Последние четыре столбца показывают частоту равенства байтов по всей странице на точном расстоянии. Приведены до пяти самых частых ненулевых шагов.","",
            "| Шаг | Страниц | Внутри | Между | Оценка | Через s | Через 2s | Через 3s | Через 4s |","|---:|---:|---:|---:|---:|---:|---:|---:|---:|"]
        focus=sorted(periods[f],key=lambda x:-x["pages"])[:5]
        for x in focus:
            parts.append(f'| {x["s"]} | {integer(x["pages"])} | '+" | ".join(pct(x[k]) for k in ["within","between","score","lag1","lag2","lag3","lag4"])+" |")
        parts+=["","| Шаг Oracle | Его оценка ниже 50% | Из них внутри ≥ 50% | Победитель дал оптимальный размер | Победил худший кратный | Шаг Oracle прошёл всё |","|---:|---:|---:|---:|---:|---:|"]
        for x in focus:parts.append("| "+" | ".join(integer(x[k]) for k in ["s","below","inner_pass","top_optimal","larger_multiple","qualified"])+" |")
    parts+=["","## Контрольные страницы","",
        "H — совпавшие пары через s, R — подтверждённые четвёрки, E — четвёрки вне фона. Нужны 4R ≥ 3H и E ≥ 54. Разбор показан даже для шагов, отсеянных раньше. Шаг 0 оставляет порядок байтов без изменений.",""]
    for recs in cards.values():parts+=example(recs)
    (details/(f+".md")).write_text("\n".join(parts),encoding="utf-8")
    return main_row,dict(file=f,pages=total("pages"),algorithm_saved=actual,oracle_saved=oracle,gap=gap,gap_pp=round(pp,7),
        skipped=total('skip_loss'),inferior_step=total('step_loss'),expansion=total('cost'),without_threshold=total('no_threshold'),
        limit_two_checks=total('checks'),limit_checks_and_score=total('both'),example=first,winner=win,applied=a["applied"],oracle_steps=a["choices"])

def run():
    introduction=(HERE/"intro.md").read_text(encoding="utf-8")
    lines=[];summary=[]
    for f in notes:
        row,item=document(f)
        lines.append(row)
        summary.append(item)
    (HERE/"README.md").write_text(introduction.replace("@TABLE@","\n".join(lines)),encoding="utf-8")
    with (HERE/"summary.csv").open("w",encoding="utf-8-sig",newline="") as out:
        wr=csv.DictWriter(out,fieldnames=list(summary[0]));wr.writeheader();wr.writerows(summary)
    print("Verified",len(summary),"datasets")

if __name__=="__main__":
    run()
