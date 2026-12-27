"""Карточка произвольной полной страницы из data. Нумерация с единицы."""
import argparse
from pathlib import Path
import struct
import sys

from figures import ROOT, REPORTS, plt, np, NEW, OLD, INK, GRAY, BLUE
from matplotlib.patches import Rectangle
from matplotlib.colors import ListedColormap
import stride
import lz4
import lz4.block

sys.dont_write_bytecode = True
from vote_reference import baseline as stride_norm

EXAMPLES = [("northwind", 2115), ("x-ray", 71), ("nci", 1512), ("chinook", 180),
            ("datastore", 5000), ("salaries", 9590), ("mr", 1300), ("sao", 200)]


def label(s):
    return f"s{s}" if s else "без shuffle"


def page_card(name, number):
    files = [p for p in (ROOT.parent / "data").glob("*/*") if p.name == name and p.is_file()]
    if len(files) != 1 or number < 1:
        raise ValueError("Укажите имя файла из data и номер страницы от 1")
    offset = 4096 * (number-1)
    with files[0].open("rb") as f:
        f.seek(offset)
        page = f.read(4096)
    if len(page) != 4096:
        raise ValueError("Нужна полная страница в пределах файла")
    old = stride_norm.decide_stride(page)[0]
    new = stride.choose_stride(page)
    cache = ROOT / "cache" / (name+".u16")
    if cache.exists():
        with cache.open("rb") as f:
            f.seek((number-1)*66)
            sizes = struct.unpack("<33H", f.read(66))
        assert old == sizes[1]
        version = "1.10.0"
    else:
        sizes = [len(lz4.block.compress(stride.shuffle(page,s),store_size=False)) for s in range(33)]
        version = lz4.library_version_string()
    options = [0, *range(2, 33)]
    best = min(options, key=sizes.__getitem__)
    candidate = new or old or best
    raw = stride.sample(page)
    probe = stride.Probe(page, raw)
    local = probe.histogram()
    fig=plt.figure(figsize=(13,7.6))
    fig.text(.04,.930,f"{name}   /   страница {number}",fontsize=21,weight="bold")
    fig.text(.04,.885,f"Смещение {offset:,} Б     ·     64 строки по 64 байта     ·     LZ4 {version}     ·     размеры без заголовков",fontsize=10,color=GRAY)
    for i,(tag,s,color) in enumerate([("LZ4",0,INK),("Делители",old,OLD),("Новый выбор",new,NEW),("Oracle",best,BLUE)]):
        x=.04+.238*i
        fig.text(x,.816,tag+"  /  "+label(s),fontsize=11,color=color)
        fig.text(x,.763,f"{sizes[s]} Б",fontsize=17,weight="bold",color=color)
    # Discrete palette makes low-valued bytes visible next to zeros.
    colors=plt.get_cmap("viridis")(np.linspace(.17,.95,255))
    cmap=ListedColormap(np.vstack(([.93,.95,.97,1],colors)))
    for i,(block,title) in enumerate([(page,"Исходный порядок"),
                                       (stride.shuffle(page,candidate),"Порядок после "+label(candidate))]):
        ax=fig.add_axes([.053+i*.315,.208,.273,.454])
        ax.set_title(title,loc="left",pad=10,fontsize=12)
        ax.imshow(np.frombuffer(block,dtype="u1").reshape(64,64),interpolation="nearest",
                  cmap=cmap,vmin=0,vmax=255,aspect="auto")
        ax.set_yticks(range(0,64,8),[str(j*64) for j in range(0,64,8)],fontsize=8)
        ax.set_xticks(range(0,64,16),[0,16,32,48],fontsize=8)
        if i==0:
            for start in stride_norm.OFFSETS:
                ax.add_patch(Rectangle((-.5,start//64-.5),64,1,fill=False,lw=1.6,ec="#ff8936",clip_on=False))
            for start in stride.OFFSETS:
                ax.add_patch(Rectangle((-.5,start//64-.5),32,1,fill=False,lw=1.65,ec="#00d9bc",clip_on=False))
    ax=fig.add_axes([.699,.511,.271,.151])
    ax.set_title("Совпадения из 256 позиций",loc="left",fontsize=11,pad=10)
    ax.bar(range(1,33),local[1:],color=[NEW if j==new else "#96a9be" for j in range(1,33)])
    ax.set_ylim(0,256)
    ax.set_yticks([0,128,256])
    ax.set_xticks([1,4,8,12,16,20,24,28,32])
    ax.tick_params(labelsize=8)
    ax=fig.add_axes([.699,.208,.271,.168])
    ax.set_title("Размер после shuffle, Б",loc="left",fontsize=11,pad=10)
    ax.bar(range(2,33),sizes[2:],color=[NEW if j==new else OLD if j==old else "#96a9be" for j in range(2,33)])
    ax.axhline(sizes[0],color=BLUE,ls="--",lw=1.4)
    ax.set_xticks([2,4,8,12,16,20,24,28,32])
    ax.set_xlabel("Шаг, байты",fontsize=9)
    ax.set_ylim(0,max(sizes)*1.09)
    ax.tick_params(labelsize=8)
    fig.text(.04,.125,"Рамки на исходной странице",color=GRAY,fontsize=10)
    fig.text(.235,.125,"■  3 × 64 Б  ·  делители",color=OLD,fontsize=10)
    fig.text(.411,.125,"■  8 × 32 Б  ·  новые опорные позиции",color=NEW,fontsize=10)
    fig.text(.04,.077,"Светлый фон — байт 00. Для сравнения читаются и смещённые байты. Пунктир справа — исходный размер LZ4.",color=GRAY,fontsize=10)
    if candidate:
        runs, edges, support = probe.evidence(candidate)
        fig.text(.04,.035,f"Для шага {candidate} найдено {runs} совпадений четырёх байтов подряд по полосе, из них {edges} вне ровных участков. Поддержка в {support} окнах из 8.",color=INK,fontsize=10)
    REPORTS.mkdir(exist_ok=True)
    dst = REPORTS / f"{name}-{number}.png"
    fig.savefig(dst, dpi=135)
    plt.close(fig)
    print(dst.name, old, new, best, sizes[0], sizes[new], sizes[best])


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("dataset", nargs="?")
    ap.add_argument("page", nargs="?", type=int, default=1)
    args = ap.parse_args()
    for pair in ([(args.dataset, args.page)] if args.dataset else EXAMPLES):
        page_card(*pair)
