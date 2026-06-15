"""
plotter.py — Medical Monitor Real-Time PC Plotter
---------------------------------------------------
Reads Arduino CSV data from serial and plots in real-time:
  Panel 1: Raw temp vs Calibrated temp
  Panel 2: Respiration BPM
  Panel 3: Breath waveform

CSV format (Arduino output):
  raw_temp,calib_temp,bpm,waveform,breath_valid,fever

Usage:
  python plotter.py [--port COM3] [--baud 115200] [--window 300]
"""

import argparse
import collections
import threading
import time

import serial
import matplotlib
import matplotlib.pyplot as plt
import matplotlib.animation as animation
from matplotlib.lines import Line2D

# ── 命令行参数 ────────────────────────────────────────────────
parser = argparse.ArgumentParser(description="Medical Monitor Real-Time Plotter")
parser.add_argument("--port",   default="COM3",   help="Serial port, e.g. COM3 or /dev/ttyUSB0")
parser.add_argument("--baud",   default=115200,   type=int, help="Baud rate, must match Config.h")
parser.add_argument("--window", default=300,      type=int, help="Number of samples to display")
args = parser.parse_args()

WINDOW = args.window

# ── 线程安全的滚动缓冲区 ──────────────────────────────────────
lock = threading.Lock()
buf_raw    = collections.deque(maxlen=WINDOW)
buf_calib  = collections.deque(maxlen=WINDOW)
buf_bpm    = collections.deque(maxlen=WINDOW)
buf_wave   = collections.deque(maxlen=WINDOW)

# 最新状态标志
latest_breath_valid = False
latest_fever        = False

# ── 串口读取线程 ──────────────────────────────────────────────
def serial_reader():
    global latest_breath_valid, latest_fever

    while True:
        try:
            ser = serial.Serial(args.port, args.baud, timeout=2)
            print(f"[plotter] Connected to {args.port} @ {args.baud}")
            while True:
                line = ser.readline().decode("utf-8", errors="ignore").strip()
                if not line or line.startswith("=") or line.startswith("C"):
                    # 跳过启动消息和 CSV 表头行
                    continue
                parts = line.split(",")
                if len(parts) != 6:
                    continue
                try:
                    raw   = float(parts[0])
                    calib = float(parts[1])
                    bpm   = float(parts[2])
                    wave  = float(parts[3])
                    bvalid = int(parts[4])
                    fever  = int(parts[5])
                except ValueError:
                    continue

                with lock:
                    buf_raw.append(raw)
                    buf_calib.append(calib)
                    buf_bpm.append(bpm if bvalid else float("nan"))
                    buf_wave.append(wave)
                    latest_breath_valid = bool(bvalid)
                    latest_fever        = bool(fever)

        except serial.SerialException as e:
            print(f"[plotter] Serial error: {e}, retrying in 2s...")
            time.sleep(2)

reader_thread = threading.Thread(target=serial_reader, daemon=True)
reader_thread.start()

# ── 图形布局 ──────────────────────────────────────────────────
fig, (ax_temp, ax_bpm, ax_wave) = plt.subplots(
    3, 1, figsize=(12, 8), sharex=False
)
fig.suptitle("Medical Monitor — Real-Time Data", fontsize=14, fontweight="bold")
fig.patch.set_facecolor("#1a1a2e")
for ax in (ax_temp, ax_bpm, ax_wave):
    ax.set_facecolor("#16213e")
    ax.tick_params(colors="white")
    ax.xaxis.label.set_color("white")
    ax.yaxis.label.set_color("white")
    ax.title.set_color("white")
    for spine in ax.spines.values():
        spine.set_edgecolor("#444466")

# Panel 1: Temperature
line_raw,   = ax_temp.plot([], [], color="#ff6b6b", lw=1.2, label="Raw Temp")
line_calib, = ax_temp.plot([], [], color="#4ecdc4", lw=1.5, label="Calibrated Temp")
ax_temp.set_ylabel("Temp (C)", color="white")
ax_temp.set_title("Body Temperature", color="white")
ax_temp.legend(facecolor="#1a1a2e", labelcolor="white", loc="upper left", fontsize=8)
ax_temp.set_ylim(30, 42)
status_text = ax_temp.text(
    0.99, 0.95, "", transform=ax_temp.transAxes,
    ha="right", va="top", fontsize=9, color="white",
    bbox=dict(boxstyle="round,pad=0.3", facecolor="#333355", alpha=0.8)
)

# Panel 2: BPM
line_bpm, = ax_bpm.plot([], [], color="#ffe66d", lw=1.5, label="Breath BPM")
ax_bpm.set_ylabel("BPM", color="white")
ax_bpm.set_title("Respiration Rate", color="white")
ax_bpm.set_ylim(0, 35)
ax_bpm.axhline(5,  color="#888", lw=0.8, linestyle="--")
ax_bpm.axhline(30, color="#888", lw=0.8, linestyle="--")

# Panel 3: Waveform
line_wave, = ax_wave.plot([], [], color="#a8edea", lw=1.0, label="Breath Waveform")
ax_wave.set_ylabel("Amplitude", color="white")
ax_wave.set_xlabel("Samples", color="white")
ax_wave.set_title("Breath Waveform", color="white")
ax_wave.axhline(0, color="#555577", lw=0.8)

plt.tight_layout(rect=[0, 0, 1, 0.96])

# ── 动画更新函数 ──────────────────────────────────────────────
def update(_frame):
    with lock:
        raw   = list(buf_raw)
        calib = list(buf_calib)
        bpm   = list(buf_bpm)
        wave  = list(buf_wave)
        bvalid = latest_breath_valid
        fever  = latest_fever

    if not raw:
        return line_raw, line_calib, line_bpm, line_wave, status_text

    xs = list(range(len(raw)))

    # 温度面板
    line_raw.set_data(xs, raw)
    line_calib.set_data(xs, calib)
    ax_temp.set_xlim(0, max(WINDOW - 1, len(raw) - 1))
    if calib:
        yc = [v for v in calib if v == v]  # 过滤 nan
        if yc:
            margin = 0.5
            ax_temp.set_ylim(min(yc) - margin, max(yc) + margin)

    # 状态标签
    parts = []
    if fever:
        parts.append("FEVER")
    if bvalid:
        parts.append("BREATH OK")
    else:
        parts.append("NO BREATH")
    status_text.set_text("  ".join(parts))
    status_text.get_bbox_patch().set_facecolor(
        "#8b0000" if fever else "#003355"
    )

    # BPM 面板
    xs_bpm = list(range(len(bpm)))
    line_bpm.set_data(xs_bpm, bpm)
    ax_bpm.set_xlim(0, max(WINDOW - 1, len(bpm) - 1))

    # 波形面板
    xs_wave = list(range(len(wave)))
    line_wave.set_data(xs_wave, wave)
    ax_wave.set_xlim(0, max(WINDOW - 1, len(wave) - 1))
    if wave:
        wmax = max(abs(v) for v in wave) or 0.05
        ax_wave.set_ylim(-wmax * 1.3, wmax * 1.3)

    return line_raw, line_calib, line_bpm, line_wave, status_text


ani = animation.FuncAnimation(
    fig, update,
    interval=50,       # 20 Hz 刷新
    blit=False,
    cache_frame_data=False
)

plt.show()
