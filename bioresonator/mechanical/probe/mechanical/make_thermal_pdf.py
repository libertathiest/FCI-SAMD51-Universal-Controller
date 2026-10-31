# Makes docs/heat-sink-analysis.pdf from the numbers measured by fem_thermal.py (2026-10-28).
# Run:  python3 make_thermal_pdf.py   (needs reportlab)
import os
from reportlab.lib.pagesizes import letter
from reportlab.lib import colors
from reportlab.lib.styles import getSampleStyleSheet, ParagraphStyle
from reportlab.lib.units import inch
from reportlab.platypus import SimpleDocTemplate, Paragraph, Spacer, Table, TableStyle, KeepTogether
from reportlab.graphics.shapes import Drawing, Line, String, Rect
from reportlab.graphics.charts.lineplots import LinePlot
from reportlab.graphics.widgets.markers import makeMarker

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "docs", "heat-sink-analysis.pdf")
AMB, K_WITH, K_NO = 25.0, 17.9, 75.2           # ambient C, rise per watt with and without the sink (FEM at 3 W)

ss = getSampleStyleSheet()
H1 = ParagraphStyle("h1", parent=ss["Title"], fontSize=20, leading=24, spaceAfter=4)
H2 = ParagraphStyle("h2", parent=ss["Heading2"], fontSize=13, spaceBefore=10, spaceAfter=3, textColor=colors.HexColor("#1b5e63"))
B = ParagraphStyle("b", parent=ss["BodyText"], fontSize=9.5, leading=12.5)
SM = ParagraphStyle("sm", parent=B, fontSize=8.5, leading=11, textColor=colors.HexColor("#555555"))


def table(rows, widths, head=True):
    t = Table(rows, colWidths=widths)
    st = [("FONTSIZE", (0, 0), (-1, -1), 9.5), ("GRID", (0, 0), (-1, -1), 0.4, colors.HexColor("#bbbbbb")),
          ("VALIGN", (0, 0), (-1, -1), "MIDDLE"), ("TOPPADDING", (0, 0), (-1, -1), 2), ("BOTTOMPADDING", (0, 0), (-1, -1), 2)]
    if head:
        st += [("BACKGROUND", (0, 0), (-1, 0), colors.HexColor("#1b5e63")), ("TEXTCOLOR", (0, 0), (-1, 0), colors.white),
               ("FONTNAME", (0, 0), (-1, 0), "Helvetica-Bold")]
    t.setStyle(TableStyle(st))
    return t


def chart():
    d = Drawing(460, 215)
    lp = LinePlot()
    lp.x, lp.y, lp.width, lp.height = 50, 32, 390, 165
    ps = [0.0, 0.5, 1.0, 1.5, 2.0, 2.5, 3.0]
    lp.data = [[(p, AMB + K_WITH * p) for p in ps], [(p, AMB + K_NO * p) for p in ps]]
    lp.lines[0].strokeColor = colors.HexColor("#1b8a8f"); lp.lines[0].strokeWidth = 2.2; lp.lines[0].symbol = makeMarker("FilledCircle")
    lp.lines[1].strokeColor = colors.HexColor("#c0392b"); lp.lines[1].strokeWidth = 2.2; lp.lines[1].symbol = makeMarker("FilledCircle")
    lp.xValueAxis.valueMin, lp.xValueAxis.valueMax, lp.xValueAxis.valueStep = 0, 3, 0.5
    lp.yValueAxis.valueMin, lp.yValueAxis.valueMax, lp.yValueAxis.valueStep = 0, 260, 20
    lp.xValueAxis.labels.fontSize = lp.yValueAxis.labels.fontSize = 8
    d.add(lp)
    y60 = 32 + 165 * 60 / 260
    d.add(Line(50, y60, 440, y60, strokeColor=colors.HexColor("#888888"), strokeDashArray=[4, 3], strokeWidth=0.8))
    d.add(String(446, y60 - 3, "60 C", fontSize=8, fillColor=colors.HexColor("#555555")))
    d.add(String(245, 8, "Continuous drive power (watts)", fontSize=9, textAnchor="middle"))
    d.add(String(50, 202, "Speaker temperature (C)", fontSize=8))
    d.add(Rect(70, 185, 10, 3, fillColor=colors.HexColor("#1b8a8f"), strokeColor=None)); d.add(String(85, 183, "with the Fischer pin heat sink", fontSize=8))
    d.add(Rect(70, 172, 10, 3, fillColor=colors.HexColor("#c0392b"), strokeColor=None)); d.add(String(85, 170, "without it", fontSize=8))
    return d


def build():
    doc = SimpleDocTemplate(OUT, pagesize=letter, leftMargin=0.75 * inch, rightMargin=0.75 * inch, topMargin=0.55 * inch, bottomMargin=0.55 * inch,
                            title="Bioresonance probe heat sink analysis", author="FCI")
    s = [Paragraph("Why the probe needs its heat sink", H1),
         Paragraph("Bioresonance probe thermal analysis, 2026-10-28 (FreeCAD FEM, CalculiX, steady state)", SM), Spacer(1, 8),
         Paragraph("The short answer", H2),
         Paragraph("The 30 mm vibration speaker turns almost all the power it is fed into heat. Inside a printed plastic head, which conducts heat very badly, "
                   "that heat has nowhere to go. A bought aluminum pin heat sink (Fischer ICK S R 28,5 x 6,5) bolted behind the speaker gives it a metal path to the air. "
                   "At 3 watts held continuously the model puts the speaker at <b>79 C with the sink</b> and about <b>250 C without it</b>.", B),
         Paragraph("What was modelled", H2),
         Paragraph("The two printed halves of the head, the speaker body, a 1.5 mm silicone thermal pad, and the heat sink drawn with its real 45 pins "
                   "(1.5 mm diameter, 4.5 mm long, 3.6 mm pitch on a 2 mm plate; the model weighs 4.41 g, the same as the datasheet). "
                   "All the drive power is applied as heat inside the speaker, and the result is the steady state after many minutes, which is the worst case.", B),
         Spacer(1, 4),
         table([["Item", "Value used"],
                ["Printed shell (ABS / PETG)", "0.17 W/m/K"], ["Aluminum heat sink", "167 W/m/K"], ["Silicone pad", "3.0 W/m/K"],
                ["Speaker body (effective, an estimate)", "15 W/m/K"], ["Outside surfaces to still air", "10 W/m2/K"],
                ["Heat sink pins and rear plate", "25 W/m2/K"], ["Surfaces inside the closed cavity", "insulated"], ["Air temperature", "25 C"]],
               [3.6 * inch, 2.4 * inch]),
         Paragraph("Fischer rates the sink at 17.3 K/W in free air. The model gives 17.9 K/W, a good agreement and the main check that the pins and air-cooling are about right.", SM),
         KeepTogether([Paragraph("Result: speaker temperature against power", H2), chart()]),
         KeepTogether([Paragraph("Results at 3 W continuous", H2),
         table([["", "With heat sink", "Without"],
                ["Speaker, hottest point", "79 C", "251 C"], ["Rise per watt", "17.9 C/W", "75.2 C/W"],
                ["Heat sink plate and pin tip", "75 C", "n/a"], ["Printed shell, top rear", "50 C", "33 C"]],
               [2.6 * inch, 1.7 * inch, 1.7 * inch]),
         Paragraph("The speaker is only about 3 C hotter than the pin tips, so nothing is stuck between them: the air is the limit, not the aluminum. More fins would help very little.", SM)]),
         Paragraph("Peak temperature by drive power", H2)]
    rows = [["Drive power", "With sink", "Without sink"]]
    for p in (0.5, 1.0, 1.5, 2.0, 3.0, 5.0):
        rows.append([f"{p:.1f} W", f"{AMB + K_WITH * p:.0f} C", f"{AMB + K_NO * p:.0f} C" + ("  (not real)" if p >= 5 else "")])
    s += [table(rows, [2.0 * inch, 2.0 * inch, 2.0 * inch]),
          Paragraph("What it means", H2),
          Paragraph("&bull; The heat sink is required above about 0.5 W. Without it the speaker overheats long before it reaches its rated power.<br/>"
                    "&bull; Keep the drive at about <b>1.5 to 2 W continuous</b> (3.5 to 4 V RMS into the 8 ohm speaker): 52 to 61 C at steady state. Short bursts above that are fine.<br/>"
                    "&bull; The 5 W speaker rating is a mechanical limit, not a continuous one in this housing. The TPA3118 amplifier at 12 V can reach 7 to 8 W, so the firmware "
                    "or the gain needs a cap.<br/>"
                    "&bull; Forced air would cut the temperature a lot, but it is not practical in a hand-held probe.", B),
          Paragraph("How sure are we", H2),
          Paragraph("These are estimates, not measurements. The speaker's internal conductivity and the two air-cooling values are guesses, and holding the probe cools the grip, "
                    "which the model ignores. A simple test would settle it: tape a thermocouple to the speaker, drive it at 1 W for 20 minutes, and compare with the 43 C the model predicts.", B),
          Spacer(1, 8),
          Paragraph("Files: <font face='Courier'>mechanical/fem_thermal.py</font> (the analysis), <font face='Courier'>docs/heat-sink-analysis.md</font> (this text), "
                    "datasheet in <font face='Courier'>docs/datasheets/</font>.", SM)]
    doc.build(s)
    print("wrote", os.path.abspath(OUT))


build()
