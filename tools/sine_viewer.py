"""
sine_viewer.py — Real-time sine wave monitor for CH32V307 Singwave firmware
============================================================================
Reads SINE: frames from USART1 (uart1) and plots them as a live oscilloscope.

Serial protocol (sent by firmware every 200 ms):
  SINE:2048,2610,3150,...,1486\r\n
        └─ 160 × uint16 (0–4095 DAC counts), comma-separated

Install:  pip install -r requirements.txt
Run:      python sine_viewer.py
"""

import sys
import numpy as np

from PyQt5.QtWidgets import (
    QApplication, QMainWindow, QWidget,
    QVBoxLayout, QHBoxLayout, QGridLayout, QFrame,
    QComboBox, QPushButton, QLabel, QSizePolicy,
    QStatusBar, QSpacerItem,
)
from PyQt5.QtCore import Qt, QThread, pyqtSignal, QTimer, QSize
from PyQt5.QtGui import QFont, QPainter, QColor, QPen, QBrush, QLinearGradient

import pyqtgraph as pg
import serial
import serial.tools.list_ports

# ── Signal parameters (must match firmware) ────────────────────────────────
VDDA       = 3.3
ADC_BITS   = 4096
LUT_SIZE   = 160
DAC_BIAS_V = 1.65
T_MS       = np.linspace(0.0, 20.0, LUT_SIZE, endpoint=False)

# ── Colour palette ─────────────────────────────────────────────────────────
C = {
    "bg0":    "#0f1117",   # window background
    "bg1":    "#161b22",   # panel / sidebar
    "bg2":    "#1c2128",   # cards
    "border": "#30363d",   # dividers
    "accent": "#58a6ff",   # blue highlights
    "green":  "#3fb950",   # connected / waveform
    "red":    "#f85149",   # limits
    "yellow": "#e3b341",   # bias line
    "text0":  "#e6edf3",   # primary text
    "text1":  "#8b949e",   # secondary text
    "plot":   "#0d1117",   # plot background
}


# ── LED indicator widget ────────────────────────────────────────────────────
class LedIndicator(QWidget):
    """Small round LED — green when on, grey when off."""
    def __init__(self, size=12, parent=None):
        super().__init__(parent)
        self._on   = False
        self._size = size
        self.setFixedSize(size + 4, size + 4)

    def set_on(self, on: bool):
        if self._on != on:
            self._on = on
            self.update()

    def paintEvent(self, _event):
        p = QPainter(self)
        p.setRenderHint(QPainter.Antialiasing)
        colour = QColor(C["green"]) if self._on else QColor("#3d4450")
        r = self._size // 2
        cx = self.width()  // 2
        cy = self.height() // 2
        # glow
        if self._on:
            glow = QColor(C["green"])
            glow.setAlpha(50)
            p.setBrush(QBrush(glow))
            p.setPen(Qt.NoPen)
            p.drawEllipse(cx - r - 3, cy - r - 3, (r + 3) * 2, (r + 3) * 2)
        # body
        p.setBrush(QBrush(colour))
        p.setPen(QPen(QColor("#000000"), 1))
        p.drawEllipse(cx - r, cy - r, r * 2, r * 2)


# ── Stat card widget ────────────────────────────────────────────────────────
class StatCard(QFrame):
    """Bordered card with a title row and a large value label."""
    def __init__(self, title: str, unit: str, parent=None):
        super().__init__(parent)
        self._unit = unit
        self.setObjectName("statCard")
        self.setFrameShape(QFrame.NoFrame)
        self.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Fixed)
        self.setMinimumHeight(72)

        lay = QVBoxLayout(self)
        lay.setContentsMargins(12, 8, 12, 8)
        lay.setSpacing(2)

        # title
        self._title_lbl = QLabel(title.upper())
        self._title_lbl.setObjectName("cardTitle")
        lay.addWidget(self._title_lbl)

        # value
        self._val_lbl = QLabel("—")
        self._val_lbl.setObjectName("cardValue")
        self._val_lbl.setAlignment(Qt.AlignRight | Qt.AlignVCenter)
        lay.addWidget(self._val_lbl)

    def set_value(self, text: str):
        self._val_lbl.setText(text)


# ── Serial reader thread ────────────────────────────────────────────────────
class SerialReader(QThread):
    data_received  = pyqtSignal(str, object)  # ("SINE" | "SQWAVE", np.ndarray Volts)
    status_changed = pyqtSignal(str)

    def __init__(self):
        super().__init__()
        self._port    = ""
        self._baud    = 115200
        self._running = False

    def connect_port(self, port: str, baud: int):
        self._port    = port
        self._baud    = baud
        self._running = True
        self.start()

    def stop(self):
        self._running = False

    def run(self):
        try:
            ser = serial.Serial(self._port, self._baud, timeout=1)
            self.status_changed.emit(f"Connected  ·  {self._port}  @  {self._baud} baud")
            ser.reset_input_buffer()
            while self._running:
                try:
                    raw  = ser.readline()
                    line = raw.decode("ascii", errors="ignore").strip()
                except Exception:
                    continue
                if line.startswith("SINE:"):
                    prefix, kind = "SINE:", "SINE"
                elif line.startswith("SQWAVE:"):
                    prefix, kind = "SQWAVE:", "SQWAVE"
                else:
                    continue
                try:
                    vals = [int(x) for x in line[len(prefix):].split(",") if x]
                    if len(vals) == LUT_SIZE:
                        volts = np.array(vals, dtype=float) * VDDA / (ADC_BITS - 1)
                        self.data_received.emit(kind, volts)
                except (ValueError, IndexError):
                    pass
            ser.close()
        except serial.SerialException as exc:
            self.status_changed.emit(f"Serial error: {exc}")
        except Exception as exc:
            self.status_changed.emit(f"Error: {exc}")
        finally:
            self.status_changed.emit("Disconnected")


# ── Main window ─────────────────────────────────────────────────────────────
_QSS = f"""
/* ── Global ──────────────────────────────────── */
QMainWindow, QWidget {{
    background-color: {C["bg0"]};
    color: {C["text0"]};
    font-family: "Segoe UI", "Inter", Arial, sans-serif;
    font-size: 10pt;
}}

/* ── Header bar ──────────────────────────────── */
QWidget#header {{
    background-color: {C["bg1"]};
    border-bottom: 1px solid {C["border"]};
}}

/* ── Sidebar panel ───────────────────────────── */
QWidget#sidebar {{
    background-color: {C["bg1"]};
    border-left: 1px solid {C["border"]};
}}

/* ── Stat card ───────────────────────────────── */
QFrame#statCard {{
    background-color: {C["bg2"]};
    border: 1px solid {C["border"]};
    border-radius: 6px;
}}
QLabel#cardTitle {{
    color: {C["text1"]};
    font-size: 8pt;
    font-weight: 600;
    letter-spacing: 1px;
}}
QLabel#cardValue {{
    color: {C["accent"]};
    font-family: "Consolas", "JetBrains Mono", monospace;
    font-size: 18pt;
    font-weight: 700;
}}

/* ── Divider line ────────────────────────────── */
QFrame#divider {{
    background-color: {C["border"]};
    max-height: 1px;
}}

/* ── Combo boxes ─────────────────────────────── */
QComboBox {{
    background-color: {C["bg2"]};
    color: {C["text0"]};
    border: 1px solid {C["border"]};
    border-radius: 5px;
    padding: 4px 28px 4px 10px;
    min-height: 28px;
    min-width: 100px;
}}
QComboBox:hover {{ border-color: {C["accent"]}; }}
QComboBox::drop-down {{
    border: none;
    width: 22px;
}}
QComboBox QAbstractItemView {{
    background-color: {C["bg2"]};
    color: {C["text0"]};
    border: 1px solid {C["border"]};
    selection-background-color: {C["border"]};
}}

/* ── Connect button ──────────────────────────── */
QPushButton#btn_connect {{
    background-color: {C["accent"]};
    color: {C["bg0"]};
    border: none;
    border-radius: 5px;
    padding: 5px 18px;
    min-height: 30px;
    font-weight: 700;
    font-size: 10pt;
    letter-spacing: 0.5px;
}}
QPushButton#btn_connect:hover  {{ background-color: #79c0ff; }}
QPushButton#btn_connect:pressed {{ background-color: #388bfd; }}
QPushButton#btn_connect[connected="true"] {{
    background-color: {C["red"]};
    color: #ffffff;
}}
QPushButton#btn_connect[connected="true"]:hover  {{ background-color: #ff7b72; }}

/* ── App title label ─────────────────────────── */
QLabel#appTitle {{
    color: {C["text0"]};
    font-size: 13pt;
    font-weight: 700;
    letter-spacing: 0.5px;
}}
QLabel#appSubtitle {{
    color: {C["text1"]};
    font-size: 9pt;
}}

/* ── Header small labels ─────────────────────── */
QLabel#hdrLabel {{
    color: {C["text1"]};
    font-size: 9pt;
}}

/* ── Sidebar section title ───────────────────── */
QLabel#sideTitle {{
    color: {C["text1"]};
    font-size: 8pt;
    font-weight: 600;
    letter-spacing: 1px;
    padding: 0 0 4px 0;
}}

/* ── Status bar ──────────────────────────────── */
QStatusBar {{
    background-color: {C["bg1"]};
    color: {C["text1"]};
    border-top: 1px solid {C["border"]};
    font-size: 9pt;
}}
QStatusBar QLabel {{ color: {C["text1"]}; padding: 0 8px; }}
"""


class MainWindow(QMainWindow):
    def __init__(self):
        super().__init__()
        self._reader    = SerialReader()
        self._rx_count  = 0
        self._connected = False

        self._reader.data_received.connect(self._on_data)
        self._reader.status_changed.connect(self._on_status)

        self._wave_kind = "SINE"    # track last received frame type

        self._setup_ui()

        self._port_timer = QTimer(self)
        self._port_timer.timeout.connect(self._refresh_ports)
        self._port_timer.start(2000)
        self._refresh_ports()

    # ── helpers ──────────────────────────────────────────────────────────
    @staticmethod
    def _h_divider():
        d = QFrame()
        d.setObjectName("divider")
        d.setFrameShape(QFrame.HLine)
        return d

    @staticmethod
    def _hdr_label(text):
        l = QLabel(text)
        l.setObjectName("hdrLabel")
        l.setAlignment(Qt.AlignVCenter)
        return l

    # ── UI construction ──────────────────────────────────────────────────
    def _setup_ui(self):
        self.setWindowTitle("Sine / Square Monitor  ·  CH32V307")
        self.setMinimumSize(1020, 620)
        self.setStyleSheet(_QSS)

        # ── Root layout: header / body (h-split) / statusbar ────────────
        root_widget = QWidget()
        self.setCentralWidget(root_widget)
        root_lay = QVBoxLayout(root_widget)
        root_lay.setContentsMargins(0, 0, 0, 0)
        root_lay.setSpacing(0)

        # ── Header ───────────────────────────────────────────────────────
        header = QWidget()
        header.setObjectName("header")
        header.setFixedHeight(58)
        h_lay = QHBoxLayout(header)
        h_lay.setContentsMargins(18, 0, 18, 0)
        h_lay.setSpacing(10)

        # title block
        title_blk = QVBoxLayout()
        title_blk.setSpacing(0)
        t1 = QLabel("WAVEFORM MONITOR")
        t1.setObjectName("appTitle")
        self._subtitle = QLabel("CH32V307  ·  SINE → PA4  |  SQUARE → PB0  ·  50 Hz")
        self._subtitle.setObjectName("appSubtitle")
        title_blk.addWidget(t1)
        title_blk.addWidget(self._subtitle)
        h_lay.addLayout(title_blk)

        h_lay.addStretch()

        # LED + connection controls
        self._led = LedIndicator(12)
        h_lay.addWidget(self._led, 0, Qt.AlignVCenter)

        h_lay.addWidget(self._hdr_label("Port"))
        self._port_combo = QComboBox()
        h_lay.addWidget(self._port_combo)

        h_lay.addWidget(self._hdr_label("Baud"))
        self._baud_combo = QComboBox()
        self._baud_combo.setMinimumWidth(90)
        for b in ["9600", "19200", "38400", "57600", "115200",
                  "230400", "460800", "921600"]:
            self._baud_combo.addItem(b)
        self._baud_combo.setCurrentText("115200")
        h_lay.addWidget(self._baud_combo)

        self._connect_btn = QPushButton("Connect")
        self._connect_btn.setObjectName("btn_connect")
        self._connect_btn.setProperty("connected", "false")
        self._connect_btn.setFixedWidth(110)
        self._connect_btn.setCursor(Qt.PointingHandCursor)
        self._connect_btn.clicked.connect(self._toggle_connect)
        h_lay.addWidget(self._connect_btn)

        root_lay.addWidget(header)

        # ── Body: plot area + sidebar ─────────────────────────────────
        body = QWidget()
        body_lay = QHBoxLayout(body)
        body_lay.setContentsMargins(0, 0, 0, 0)
        body_lay.setSpacing(0)

        # plot wrapper
        plot_wrapper = QWidget()
        plot_wrap_lay = QVBoxLayout(plot_wrapper)
        plot_wrap_lay.setContentsMargins(14, 12, 8, 8)

        pg.setConfigOptions(antialias=True, background=C["plot"],
                            foreground=C["text1"])

        self._plot = pg.PlotWidget()
        self._plot.setLabel(
            "left", '<span style="color:{};font-size:9pt;">Voltage (V)</span>'.format(C["text1"]))
        self._plot.setLabel(
            "bottom", '<span style="color:{};font-size:9pt;">Time (ms)</span>'.format(C["text1"]))
        self._plot.showGrid(x=True, y=True, alpha=0.15)
        self._plot.setYRange(0.0, 3.3)
        self._plot.setXRange(0.0, 20.0)
        self._plot.getAxis("left").setTickFont(QFont("Consolas", 8))
        self._plot.getAxis("bottom").setTickFont(QFont("Consolas", 8))
        self._plot.getPlotItem().setContentsMargins(4, 4, 4, 4)

        # waveform fill
        self._fill = pg.FillBetweenItem(
            pg.PlotDataItem(T_MS, np.full(LUT_SIZE, DAC_BIAS_V)),
            pg.PlotDataItem(T_MS, np.full(LUT_SIZE, DAC_BIAS_V)),
            brush=pg.mkBrush(QColor(58, 130, 246, 30)),
        )
        self._plot.addItem(self._fill)

        # reference lines
        self._plot.addLine(
            y=DAC_BIAS_V,
            pen=pg.mkPen(C["yellow"], style=Qt.DashLine, width=1),
            label="BIAS 1.65V",
            labelOpts={"color": C["yellow"], "position": 0.05, "fill": None},
        )
        self._plot.addLine(
            y=3.1,
            pen=pg.mkPen(C["red"], style=Qt.DotLine, width=1),
            label="3.1V",
            labelOpts={"color": C["red"], "position": 0.05, "fill": None},
        )
        self._plot.addLine(
            y=0.2,
            pen=pg.mkPen(C["red"], style=Qt.DotLine, width=1),
            label="0.2V",
            labelOpts={"color": C["red"], "position": 0.05, "fill": None},
        )

        # main waveform curve
        self._curve = self._plot.plot(
            T_MS,
            np.full(LUT_SIZE, DAC_BIAS_V),
            pen=pg.mkPen(C["green"], width=2),
        )
        # flat baseline for fill
        self._baseline = pg.PlotDataItem(T_MS, np.full(LUT_SIZE, DAC_BIAS_V),
                                         pen=None)
        self._plot.addItem(self._baseline)

        plot_wrap_lay.addWidget(self._plot)
        body_lay.addWidget(plot_wrapper, stretch=1)

        # ── Sidebar ──────────────────────────────────────────────────────
        sidebar = QWidget()
        sidebar.setObjectName("sidebar")
        sidebar.setFixedWidth(200)
        sb_lay = QVBoxLayout(sidebar)
        sb_lay.setContentsMargins(14, 16, 14, 16)
        sb_lay.setSpacing(10)

        sec = QLabel("STATISTICS")
        sec.setObjectName("sideTitle")
        sb_lay.addWidget(sec)
        sb_lay.addWidget(self._h_divider())

        self._card_freq  = StatCard("Frequency", "Hz")
        self._card_vpp   = StatCard("Vpp",        "V")
        self._card_vdc   = StatCard("Vdc",        "V")
        self._card_vpeak = StatCard("Vpeak",      "V")

        for card in (self._card_freq, self._card_vpp,
                     self._card_vdc, self._card_vpeak):
            sb_lay.addWidget(card)

        sb_lay.addStretch()

        rx_sec = QLabel("LINK")
        rx_sec.setObjectName("sideTitle")
        sb_lay.addWidget(rx_sec)
        sb_lay.addWidget(self._h_divider())

        self._card_rx = StatCard("RX Frames", "")
        self._card_rx.set_value("0")
        sb_lay.addWidget(self._card_rx)

        body_lay.addWidget(sidebar)
        root_lay.addWidget(body, stretch=1)

        # ── Status bar ───────────────────────────────────────────────────
        sb = QStatusBar()
        self.setStatusBar(sb)
        self._status_lbl = QLabel("●  Not connected")
        self._rx_rate    = QLabel("")
        sb.addWidget(self._status_lbl, 1)
        sb.addPermanentWidget(self._rx_rate)

    # ── Slots ────────────────────────────────────────────────────────────
    def _refresh_ports(self):
        if self._connected:
            return
        current = self._port_combo.currentText()
        self._port_combo.blockSignals(True)
        self._port_combo.clear()
        for p in sorted(serial.tools.list_ports.comports(),
                        key=lambda x: x.device):
            self._port_combo.addItem(p.device)
        idx = self._port_combo.findText(current)
        if idx >= 0:
            self._port_combo.setCurrentIndex(idx)
        self._port_combo.blockSignals(False)

    def _toggle_connect(self):
        if not self._connected:
            port = self._port_combo.currentText()
            if not port:
                self._status_lbl.setText("●  No COM port selected")
                return
            baud = int(self._baud_combo.currentText())
            self._connected = True
            self._connect_btn.setText("Disconnect")
            self._connect_btn.setProperty("connected", "true")
            self._connect_btn.style().polish(self._connect_btn)
            self._port_combo.setEnabled(False)
            self._baud_combo.setEnabled(False)
            self._led.set_on(True)
            self._reader.connect_port(port, baud)
        else:
            self._reader.stop()
            self._connected = False
            self._connect_btn.setText("Connect")
            self._connect_btn.setProperty("connected", "false")
            self._connect_btn.style().polish(self._connect_btn)
            self._port_combo.setEnabled(True)
            self._baud_combo.setEnabled(True)
            self._led.set_on(False)

    def _on_data(self, kind: str, volts: np.ndarray):
        # choose curve colour by waveform type
        if kind != self._wave_kind:
            self._wave_kind = kind
            colour = C["green"] if kind == "SINE" else C["accent"]
            self._curve.setPen(pg.mkPen(colour, width=2))
            self._subtitle.setText(
                f"CH32V307  ·  Last frame: {kind}  ·  50 Hz"
            )

        # update waveform
        self._curve.setData(T_MS, volts)
        bias_line = np.full(LUT_SIZE, DAC_BIAS_V)
        self._fill.setCurves(
            pg.PlotDataItem(T_MS, volts),
            pg.PlotDataItem(T_MS, bias_line),
        )

        # compute stats
        vmax  = float(np.max(volts))
        vmin  = float(np.min(volts))
        vdc   = float(np.mean(volts))
        vpeak = (vmax - vmin) / 2.0
        vpp   = vmax - vmin

        self._card_freq.set_value("50 Hz")
        self._card_vpp.set_value(f"{vpp:.3f} V")
        self._card_vdc.set_value(f"{vdc:.3f} V")
        self._card_vpeak.set_value(f"±{vpeak:.3f} V")

        self._rx_count += 1
        self._card_rx.set_value(str(self._rx_count))
        self._rx_rate.setText(f"5 frames/s  ·  {self._rx_count} total")

    def _on_status(self, msg: str):
        dot = "●  "
        self._status_lbl.setText(dot + msg)
        if "Disconnected" in msg or "error" in msg.lower():
            self._led.set_on(False)
            self._connected = False
            self._connect_btn.setText("Connect")
            self._connect_btn.setProperty("connected", "false")
            self._connect_btn.style().polish(self._connect_btn)
            self._port_combo.setEnabled(True)
            self._baud_combo.setEnabled(True)

    def closeEvent(self, event):
        self._reader.stop()
        self._reader.wait(2000)
        event.accept()


# ── Entry point ──────────────────────────────────────────────────────────────
if __name__ == "__main__":
    app = QApplication(sys.argv)
    app.setStyle("Fusion")
    win = MainWindow()
    win.show()
    sys.exit(app.exec_())
