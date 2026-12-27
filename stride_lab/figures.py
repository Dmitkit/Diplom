"""Static scientific figures for the native benchmark."""
import os
import csv
from pathlib import Path

ROOT = Path(__file__).resolve().parent
REPORTS = ROOT / "reports"
os.environ["MPLCONFIGDIR"] = str(ROOT / "cache/matplotlib")
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.lines import Line2D
import numpy as np

INK, GRAY, OLD, NEW, BLUE = "#182d45", "#536578", "#c45a21", "#007968", "#3263c4"
plt.rcParams.update({"font.family":"DejaVu Sans", "font.size":10, "text.color":INK,
                     "axes.labelcolor":GRAY, "xtick.color":GRAY, "ytick.color":GRAY,
                     "axes.spines.top":False, "axes.spines.right":False, "axes.edgecolor":"#b3c2d0",
                     "axes.titleweight":"bold", "axes.titlecolor":INK, "figure.facecolor":"white"})


def data(name):
    with (REPORTS / name).open(encoding="utf-8") as f:
        return list(csv.DictReader(f))


def points(ax, rows, title, labels=True):
    ax.set_title(title, loc="left", fontsize=13, pad=9)
    ax.set_xscale("log")
    ax.grid(which="major", color="#e1e9ee", lw=.9)
    ax.set_axisbelow(True)
    ref = []
    for r in rows:
        kind = r["method"]
        v, e = float(r["speed"]), float(r["efficiency"])
        color = {"fast":GRAY, "hc":BLUE, "old":OLD, "new":NEW}[kind]
        if kind in ("fast", "hc"):
            ref.append((v, e))
        marker = {"fast":"o", "hc":"s", "old":"X", "new":"D"}[kind]
        important = kind=="new" and r["level"]=="1"
        ax.scatter(v, e, c=color, marker=marker, s=68 if important else 31,
                   zorder=4 if important else 3, edgecolors="white", linewidths=.6)
        if important and labels:
            ax.annotate(f"{e:.2f}%  ·  {v:.0f} МиБ/с", (v,e), xytext=(-9,11 if title=="datastore" else 1),
                        textcoords="offset points", color=NEW, fontsize=9, weight="bold",
                        ha="right", va="center", bbox={"fc":"white","ec":"none","alpha":.84,"pad":1})
    high, frontier = -float("inf"), []
    for v,e in sorted(ref,reverse=True):
        if e > high:
            frontier.append((v,e))
            high=e
    # Staircase for the best measured saving at speed >= x.
    x,y = zip(*frontier[::-1])
    ax.step(x, y, where="pre", color="#8295a9", linewidth=1.2, zorder=1)
    ax.margins(.12,.18)


def pareto():
    rows = data("pareto.csv")
    fig, axes=plt.subplots(2,3,figsize=(14,7.9))
    fig.subplots_adjust(left=.065,right=.985,top=.81,bottom=.12,wspace=.22,hspace=.41)
    fig.text(.028,.945,"Сжатие страниц 4 КиБ и скорость кодирования",fontsize=20,weight="bold")
    fig.text(.028,.895,"Правее — быстрее, выше — меньше байтов. Ступени показывают доступные точки LZ4. Подписан новый вариант с fast1.",color=GRAY,fontsize=11)
    labels = [("o",GRAY,"LZ4 fast"),("s",BLUE,"LZ4 HC"),("X",OLD,"Делители 0,5"),("D",NEW,"Новый выбор + fast")]
    handles = [Line2D([],[],marker=m,linestyle="",color=c,label=l,markersize=7) for m,c,l in labels]
    fig.legend(handles=handles,ncol=4,loc="upper right",bbox_to_anchor=(.992,.986),frameon=False,handletextpad=.3,columnspacing=1.2)
    for ax,name in zip(axes.flat,("datastore","northwind","chinook","mr","x-ray","sao")):
        points(ax,[r for r in rows if r["file"]==name],name)
    fig.text(.013,.47,"Экономия места, %",rotation=90,ha="center",va="center",fontsize=11)
    fig.text(.52,.054,"Скорость, МиБ/с   ·   логарифмическая шкала",ha="center",fontsize=11)
    fig.text(.028,.012,"Один поток, LZ4 1.10.0, до 1024 страниц на файл. Медиана пяти повторов. Включены выбор шага, перестановка, LZ4 и запись заголовка.",fontsize=9,color=GRAY)
    fig.savefig(REPORTS / "pareto.png",dpi=145)
    plt.close(fig)


def shifts():
    rows=data("alignment.csv")
    fig,axs=plt.subplots(2,3,figsize=(13.5,7.5))
    fig.subplots_adjust(left=.068,right=.982,top=.815,bottom=.14,wspace=.24,hspace=.42)
    fig.text(.025,.935,"Что меняет сдвиг границы страницы",fontsize=20,weight="bold")
    fig.text(.025,.875,"Каждый результат отсчитан от LZ4 fast1 на тех же сдвинутых страницах. Ниже нуля — потери от перестановки.",color=GRAY,fontsize=11)
    for ax,name in zip(axs.flat,("northwind","chinook","mr","calgary","nci","x-ray")):
        group=[r for r in rows if r["file"]==name]
        ax.set_title(name,loc="left",fontsize=13)
        ax.axhline(0,color="#93a6b5",lw=.9)
        ax.grid(axis="y",color="#e3eaf0")
        ax.set_axisbelow(True)
        for key,c,lab,m in [("oracle",BLUE,"Oracle","o"),("old",OLD,"Делители 0,5","x"),("new",NEW,"Новый выбор","D")]:
            vals=[100*(int(r["base"])-int(r[key]))/(4096*int(r["pages"])) for r in group]
            ax.plot(range(len(vals)),vals,color=c,label=lab,marker=m,ms=5 if key=="oracle" else 3.8,lw=1.6,
                    linestyle="--" if key=="oracle" else "-")
        ax.set_xticks(range(len(group)),[r["offset"] for r in group],fontsize=9)
        ax.margins(y=.15)
    fig.legend(*axs.flat[0].get_legend_handles_labels(),loc="upper right",bbox_to_anchor=(.985,.985),frameon=False,ncol=3)
    fig.text(.015,.47,"Выигрыш к fast1, п.п.",rotation=90,ha="center",va="center",fontsize=11)
    fig.text(.51,.058,"Сдвиг начала окна, байты   ·   отдельные испытания",ha="center",fontsize=11)
    fig.text(.025,.015,"Без заголовков. До 512 одних и тех же позиций на файл. Линии соединяют измерения, расстояние между точками условное.",fontsize=9,color=GRAY)
    fig.savefig(REPORTS/"alignment.png",dpi=145)
    plt.close(fig)


if __name__ == "__main__":
    pareto()
    shifts()
