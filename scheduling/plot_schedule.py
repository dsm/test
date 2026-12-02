"""10 kHz tabanlı statik task zamanlamasını çizer.

Slot = 100 µs (10 kHz IRQ periyodu). Her slot'ta önce 10 kHz task'ı,
ardından o slot'a atanmış en fazla bir task çalışır.

Çalıştırma:  python3 plot_schedule.py   ->  task_schedule.png
"""

import matplotlib.pyplot as plt
from matplotlib.patches import Rectangle

SLOT_US = 100

# Temsili süreler (gerçek WCET değerleri bilinince buradan güncelleyin)
C_ISR_US = 20    # 10 kHz IRQ task'ı
C_TASK_US = 50   # slot'a atanmış task (2k / 1k / 100Hz / 1Hz)

# Renkler: task türüne göre sabit (doğrulanmış kategorik palet, sabit sıra)
COL = {
    "10k": "#257de0",
    "2k": "#f47230",
    "1kA": "#00b894",
    "1kB": "#f2a600",
    "100": "#ee7fac",
    "1Hz": "#008a17",
    "tx": "#6a4ce2",
    "sync": "#ec4647",
}
TEXT = "#191919"
TEXT2 = "#666666"
GRID = "#e6e6e6"
IDLE = "#f3f3f3"

# Task tanımları: (ad, renk anahtarı, periyot [slot], offset [slot])
TASKS = [
    ("IRQ 10 kHz", "10k", 1, 0),
    ("DDV 2 kHz", "2k", 5, 1),
    ("RAM 1 kHz", "1kA", 10, 2),
    ("CAN 1 kHz", "1kB", 10, 3),
    ("CAN TX 100 Hz", "tx", 100, 14),
    ("BIT1 100 Hz", "100", 100, 4),
    ("BIT2 100 Hz", "100", 100, 24),
    ("BIT3 100 Hz", "100", 100, 44),
    ("BIT4 100 Hz", "100", 100, 64),
    ("BIT5 100 Hz", "100", 100, 84),
    ("LOG 1 Hz", "1Hz", 10000, 5),
    ("TSYNC 1 kHz", "sync", 10, 8),
]

SHORT = {"2k": "DDV", "1kA": "RAM", "1kB": "CAN", "1Hz": "LOG", "tx": "CAN TX", "sync": "TSYNC"}


def slots_of(period, offset, n_slots):
    return [k for k in range(offset, n_slots, period)]


def slot_owner(k):
    """10 kHz dışında k. slot'ta çalışan task (yoksa None)."""
    for name, key, period, offset in TASKS[1:]:
        if k >= offset and (k - offset) % period == 0:
            return name, key
    return None


def style_axis(ax):
    for s in ("top", "right", "left"):
        ax.spines[s].set_visible(False)
    ax.spines["bottom"].set_color(TEXT2)
    ax.tick_params(colors=TEXT2, labelsize=9)
    ax.tick_params(axis="y", length=0, labelcolor=TEXT, labelsize=10)


def gantt(ax, tasks, n_slots, title, label_tasks=False):
    rows = list(reversed(tasks))
    h = 0.6
    for i, (name, key, period, offset) in enumerate(rows):
        for k in slots_of(period, offset, n_slots):
            t0 = k * SLOT_US
            if key == "10k":
                ax.add_patch(Rectangle((t0, i - h / 2), C_ISR_US, h,
                                       color=COL[key], lw=0))
            else:
                ax.add_patch(Rectangle((t0 + C_ISR_US, i - h / 2), C_TASK_US, h,
                                       color=COL[key], lw=0))
                if label_tasks:
                    ax.text(t0 + C_ISR_US + C_TASK_US / 2, i + h / 2 + 0.08,
                            f"{k * SLOT_US / 1000:g} ms" if n_slots > 10
                            else f"{k * SLOT_US} µs",
                            ha="center", va="bottom", fontsize=8, color=TEXT2)
    ax.set_yticks(range(len(rows)))
    ax.set_yticklabels([r[0] for r in rows])
    ax.set_ylim(-0.7, len(rows) - 0.1)
    ax.set_xlim(0, n_slots * SLOT_US)
    ax.set_title(title, loc="left", fontsize=13, color=TEXT, pad=22,
                 fontweight="bold")
    style_axis(ax)


def main():
    fig = plt.figure(figsize=(16, 19), dpi=150)
    gs = fig.add_gridspec(3, 1, height_ratios=[1.0, 1.35, 1.25], hspace=0.42)

    # ---------- Panel 1: ilk 1 ms (slot içi detay) ----------
    ax1 = fig.add_subplot(gs[0])
    tasks1 = [t for t in TASKS if t[3] < 10]
    for k in (0, 7, 9):  # yalnızca 10 kHz'in çalıştığı slot'lar
        ax1.axvspan(k * SLOT_US + C_ISR_US, (k + 1) * SLOT_US,
                    color=IDLE, lw=0, zorder=0)
    gantt(ax1, tasks1, 10,
          "1) İlk 1 ms: her 100 µs'lik slot'ta 10 kHz + en fazla bir task",
          label_tasks=True)
    for k in range(11):
        ax1.axvline(k * SLOT_US, color=GRID, lw=1, zorder=0)
    for k in range(10):
        ax1.text(k * SLOT_US + SLOT_US / 2, len(tasks1) - 0.05, f"slot {k}",
                 ha="center", va="bottom", fontsize=9, color=TEXT2)
    for k in (0, 7, 9):
        ax1.text(k * SLOT_US + 60, -0.55, "boş kalmalı" if k == 7 else "boş",
                 ha="center", va="center", fontsize=8, color=TEXT2,
                 style="italic")
    ax1.set_xticks(range(0, 1001, 100))
    ax1.set_xlabel("zaman (µs)", color=TEXT2)

    # ---------- Panel 2: 10 ms çerçeve ----------
    ax2 = fig.add_subplot(gs[1])
    gantt(ax2, TASKS, 100,
          "2) 10 ms çerçeve: BIT'ler çift ms'lerde, CAN TX 1.4 ms'de "
          "(LOG yalnızca saniyenin ilk çerçevesinde)")
    for ms in range(11):
        ax2.axvline(ms * 1000, color=GRID, lw=1, zorder=0)
    rows = list(reversed(TASKS))
    for i, (name, key, period, offset) in enumerate(rows):
        if key in ("100", "1Hz", "tx"):
            t = offset * SLOT_US / 1000
            ax2.text(offset * SLOT_US + C_ISR_US + C_TASK_US + 80, i,
                     f"t = {t:g} ms", va="center", fontsize=9, color=TEXT2)
    ax2.set_xticks(range(0, 10001, 1000))
    ax2.set_xticklabels([f"{m}" for m in range(11)])
    ax2.set_xlabel("zaman (ms)", color=TEXT2)

    # ---------- Panel 3: slot haritası 10 ms x 10 slot ----------
    ax3 = fig.add_subplot(gs[2])
    for ms in range(10):
        for s in range(10):
            k = ms * 10 + s
            owner = slot_owner(k)
            y = 9 - ms
            if owner:
                name, key = owner
                label = name.split()[0] if key == "100" else SHORT[key]
                if key == "1Hz":
                    label = "LOG*"
                ax3.add_patch(Rectangle((s + 0.04, y + 0.06), 0.92, 0.88,
                                        color=COL[key], lw=0))
                ink = "#ffffff" if key in ("tx", "1Hz", "sync") else TEXT
                ax3.text(s + 0.5, y + 0.5, label, ha="center", va="center",
                         fontsize=11, color=ink, fontweight="bold")
            else:
                ax3.add_patch(Rectangle((s + 0.04, y + 0.06), 0.92, 0.88,
                                        color=IDLE, lw=0))
                ax3.text(s + 0.5, y + 0.5, "·", ha="center", va="center",
                         fontsize=14, color=TEXT2)
            # her hücrenin solunda 10 kHz şeridi
            ax3.add_patch(Rectangle((s + 0.04, y + 0.06), 0.09, 0.88,
                                    color=COL["10k"], lw=0))
    ax3.set_xlim(0, 10)
    ax3.set_ylim(0, 10)
    ax3.set_xticks([s + 0.5 for s in range(10)])
    ax3.set_xticklabels([f"slot {s}\n+{s * 100} µs" for s in range(10)])
    ax3.set_yticks([9 - ms + 0.5 for ms in range(10)])
    ax3.set_yticklabels([f"{ms}. ms" for ms in range(10)])
    ax3.xaxis.tick_top()
    ax3.set_title("3) Slot haritası (10 ms × 10 slot): kim hangi hücrede "
                  "çalışıyor", loc="left", fontsize=13, color=TEXT,
                  fontweight="bold", pad=42)
    for s in ax3.spines.values():
        s.set_visible(False)
    ax3.tick_params(length=0, labelsize=9, colors=TEXT2)
    ax3.text(0, -0.45,
             "Mavi şerit = her slot'un başındaki 10 kHz IRQ.   "
             "·  = yalnızca 10 kHz çalışır (boş/yedek; slot 7 TSYNC için boş kalmalı).   "
             "* LOG yalnızca saniyenin ilk 10 ms çerçevesinde (t = 0.5 ms); "
             "diğer 99 çerçevede o hücre boştur.",
             fontsize=9, color=TEXT2, va="top")

    # ---------- Ortak açıklama ----------
    legend_items = [
        ("IRQ 10 kHz", "10k"), ("DDV 2 kHz", "2k"), ("RAM 1 kHz", "1kA"),
        ("CAN 1 kHz", "1kB"), ("CAN TX 100 Hz", "tx"),
        ("BIT1..5 100 Hz", "100"), ("LOG 1 Hz", "1Hz"),
        ("TSYNC 1 kHz", "sync"),
    ]
    handles = [Rectangle((0, 0), 1, 1, color=COL[k]) for _, k in legend_items]
    fig.legend(handles, [n for n, _ in legend_items], loc="upper center",
               ncol=8, frameon=False, fontsize=11, bbox_to_anchor=(0.5, 0.985),
               handlelength=1.2, labelcolor=TEXT)
    fig.suptitle("10 kHz tabanlı statik task zamanlaması (slot = 100 µs, "
                 "hiperperiyot = 1 s)", fontsize=16, color=TEXT,
                 fontweight="bold", y=1.0)
    fig.text(0.5, 0.955,
             f"Çubuk uzunlukları temsilidir: 10 kHz = {C_ISR_US} µs, slot "
             f"task'ı = {C_TASK_US} µs. Slot başına en kötü yük = C(10k) + "
             "max(Cᵢ) ≤ 100 µs.",
             ha="center", fontsize=10, color=TEXT2)

    out = "task_schedule.png"
    fig.savefig(out, bbox_inches="tight", facecolor="white")
    print("yazıldı:", out)


if __name__ == "__main__":
    main()
