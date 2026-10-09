from pathlib import Path
from docx import Document
from docx.shared import Inches, Pt, RGBColor
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.enum.table import WD_TABLE_ALIGNMENT, WD_CELL_VERTICAL_ALIGNMENT
from docx.enum.style import WD_STYLE_TYPE
from docx.oxml import OxmlElement
from docx.oxml.ns import qn

OUT_DIR = Path('/Users/jesse/Documents/FCI-SAMD51-Universal-Controller/reviews')
OUT_DIR.mkdir(parents=True, exist_ok=True)
OUT = OUT_DIR / 'SAMD51_Controller_Schematic_Inspection_2026-08-04.docx'

BLUE = '2E74B5'
DARK = '1F4D78'
INK = '1F2933'
MUTED = '5B6573'
RED = '9B1C1C'
GOLD = '7A5A00'
LIGHT_BLUE = 'E8EEF5'
LIGHT_RED = 'FCEBEC'
LIGHT_GOLD = 'FFF6D6'


def shade(cell, fill):
    tc_pr = cell._tc.get_or_add_tcPr()
    shd = OxmlElement('w:shd')
    shd.set(qn('w:fill'), fill)
    tc_pr.append(shd)


def set_cell_margins(cell, top=80, start=120, bottom=80, end=120):
    tc = cell._tc
    tc_pr = tc.get_or_add_tcPr()
    tc_mar = tc_pr.first_child_found_in('w:tcMar')
    if tc_mar is None:
        tc_mar = OxmlElement('w:tcMar')
        tc_pr.append(tc_mar)
    for m, value in [('top', top), ('start', start), ('bottom', bottom), ('end', end)]:
        node = tc_mar.find(qn(f'w:{m}'))
        if node is None:
            node = OxmlElement(f'w:{m}')
            tc_mar.append(node)
        node.set(qn('w:w'), str(value))
        node.set(qn('w:type'), 'dxa')


def set_table_widths(table, widths):
    table.autofit = False
    table.alignment = WD_TABLE_ALIGNMENT.LEFT
    tbl_pr = table._tbl.tblPr
    tbl_w = tbl_pr.first_child_found_in('w:tblW')
    if tbl_w is None:
        tbl_w = OxmlElement('w:tblW')
        tbl_pr.append(tbl_w)
    tbl_w.set(qn('w:w'), '9360')
    tbl_w.set(qn('w:type'), 'dxa')
    for row in table.rows:
        for index, width in enumerate(widths):
            cell = row.cells[index]
            cell.width = Inches(width)
            tc_w = cell._tc.get_or_add_tcPr().first_child_found_in('w:tcW')
            if tc_w is None:
                tc_w = OxmlElement('w:tcW')
                cell._tc.get_or_add_tcPr().append(tc_w)
            tc_w.set(qn('w:w'), str(int(width * 1440)))
            tc_w.set(qn('w:type'), 'dxa')
            set_cell_margins(cell)
            cell.vertical_alignment = WD_CELL_VERTICAL_ALIGNMENT.CENTER


def set_run(run, size=11, color=INK, bold=False, italic=False):
    run.font.name = 'Calibri'
    run._element.rPr.rFonts.set(qn('w:ascii'), 'Calibri')
    run._element.rPr.rFonts.set(qn('w:hAnsi'), 'Calibri')
    run.font.size = Pt(size)
    run.font.color.rgb = RGBColor.from_string(color)
    run.bold = bold
    run.italic = italic


def add_para(doc, text='', style=None, before=0, after=6, size=11, color=INK, bold=False, italic=False):
    p = doc.add_paragraph(style=style)
    p.paragraph_format.space_before = Pt(before)
    p.paragraph_format.space_after = Pt(after)
    p.paragraph_format.line_spacing = 1.1
    if text:
        set_run(p.add_run(text), size=size, color=color, bold=bold, italic=italic)
    return p


def add_bullet(doc, text, level=0, color=INK):
    p = doc.add_paragraph(style='List Bullet' if level == 0 else 'List Bullet 2')
    p.paragraph_format.space_after = Pt(4)
    p.paragraph_format.line_spacing = 1.15
    set_run(p.add_run(text), size=10.5, color=color)
    return p


def add_number(doc, text):
    p = doc.add_paragraph(style='List Number')
    p.paragraph_format.space_after = Pt(5)
    p.paragraph_format.line_spacing = 1.15
    set_run(p.add_run(text), size=10.5)
    return p


def add_code_block(doc, lines):
    p = doc.add_paragraph()
    p.paragraph_format.left_indent = Inches(0.25)
    p.paragraph_format.space_before = Pt(2)
    p.paragraph_format.space_after = Pt(8)
    p.paragraph_format.line_spacing = 1.0
    run = p.add_run(lines)
    run.font.name = 'Courier New'
    run._element.rPr.rFonts.set(qn('w:ascii'), 'Courier New')
    run._element.rPr.rFonts.set(qn('w:hAnsi'), 'Courier New')
    run.font.size = Pt(9.2)
    run.font.color.rgb = RGBColor.from_string('263238')
    return p


def add_heading(doc, text, level=1):
    p = doc.add_paragraph()
    p.paragraph_format.space_before = Pt(14 if level == 1 else 9)
    p.paragraph_format.space_after = Pt(5)
    run = p.add_run(text)
    set_run(run, size=16 if level == 1 else 12.5, color=BLUE if level == 1 else DARK, bold=True)
    return p


doc = Document()
section = doc.sections[0]
section.top_margin = Inches(0.75)
section.bottom_margin = Inches(0.75)
section.left_margin = Inches(0.8)
section.right_margin = Inches(0.8)
section.header_distance = Inches(0.35)
section.footer_distance = Inches(0.35)

styles = doc.styles
normal = styles['Normal']
normal.font.name = 'Calibri'
normal._element.rPr.rFonts.set(qn('w:ascii'), 'Calibri')
normal._element.rPr.rFonts.set(qn('w:hAnsi'), 'Calibri')
normal.font.size = Pt(11)

header = section.header.paragraphs[0]
header.alignment = WD_ALIGN_PARAGRAPH.RIGHT
set_run(header.add_run('BioResonance SAMD51 Universal Controller  |  Schematic Inspection'), size=8.5, color=MUTED)
footer = section.footer.paragraphs[0]
footer.alignment = WD_ALIGN_PARAGRAPH.CENTER
set_run(footer.add_run('Working review — correct blockers before PCB layout.'), size=8.5, color=MUTED, italic=True)

title = doc.add_paragraph()
title.paragraph_format.space_after = Pt(2)
set_run(title.add_run('SAMD51 Controller Schematic Inspection'), size=22, color=INK, bold=True)
sub = doc.add_paragraph()
sub.paragraph_format.space_after = Pt(12)
set_run(sub.add_run('BioResonance / FCI / FS10 Universal Controller — Current Main Sheet'), size=12, color=MUTED)

meta = doc.add_table(rows=3, cols=2)
set_table_widths(meta, [1.35, 5.15])
meta.style = 'Table Grid'
for row, (label, value) in zip(meta.rows, [
    ('Date', 'August 4, 2026'),
    ('Reviewed file', 'FCI-SAMD51-Universal-Controller.kicad_sch'),
    ('Review status', 'Working schematic — four electrical blockers found before PCB layout'),
]):
    shade(row.cells[0], LIGHT_BLUE)
    p = row.cells[0].paragraphs[0]
    set_run(p.add_run(label), size=10, color=DARK, bold=True)
    p = row.cells[1].paragraphs[0]
    set_run(p.add_run(value), size=10)

add_heading(doc, 'Bottom Line')
lead = add_para(doc, before=0, after=7, size=11)
set_run(lead.add_run('The overall architecture is promising and the recent signal assignments are coherent. '), bold=False)
set_run(lead.add_run('Do not route or order the board until the four blockers below are corrected.'), color=RED, bold=True)

table = doc.add_table(rows=1, cols=3)
set_table_widths(table, [1.35, 3.55, 1.6])
table.style = 'Table Grid'
for cell, text in zip(table.rows[0].cells, ['Priority', 'Finding', 'Required action']):
    shade(cell, LIGHT_BLUE)
    set_run(cell.paragraphs[0].add_run(text), size=10, color=DARK, bold=True)

findings = [
    ('BLOCKER', 'SAMD51 VDDCORE and VSW are tied to +3.3 V in the custom symbol power block.', 'Correct core-power wiring.'),
    ('BLOCKER', '+3.3 V rail has no main regulator source on the sheet.', 'Add the 5 V → 3.3 V LDO.'),
    ('BLOCKER', 'USB_PRESENT currently senses +5 V, not USB VBUS; its shown divider is not a valid logic-high signal.', 'Reconnect detector to VUSB and revise divider.'),
    ('BLOCKER', 'AP63200 feedback values set the rail to approximately 5.31 V, not nominal 5.0 V.', 'Change buck feedback resistors.'),
]
for priority, finding, action in findings:
    cells = table.add_row().cells
    shade(cells[0], LIGHT_RED)
    set_run(cells[0].paragraphs[0].add_run(priority), size=9.5, color=RED, bold=True)
    set_run(cells[1].paragraphs[0].add_run(finding), size=9.5)
    set_run(cells[2].paragraphs[0].add_run(action), size=9.5, color=DARK, bold=True)

add_heading(doc, 'Required Corrections')

add_heading(doc, '1. SAMD51 core-power wiring', level=2)
add_para(doc, 'This is the most important correction. The MCU core-power pins must not be treated as ordinary 3.3 V supply pins.', after=4)
add_bullet(doc, 'VDDANA, all VDDIO pins, and VDDIOB: connect to +3.3 V with their required local bypass capacitors.')
add_bullet(doc, 'VDDCORE, physical pin 41: remove the +3.3 V connection. Connect VDDCORE only to a 1 µF capacitor to GND, placed immediately beside the MCU.')
add_bullet(doc, 'VSW, physical pin 43: leave no-connect when using the default internal linear-regulator mode. It is only used with an external inductor if the MCU’s switching mode is deliberately implemented.')
note = add_para(doc, before=4, after=8, size=10.2, color=RED, bold=True)
note.add_run('Reason: VDDCORE is the MCU’s internal approximately 1.2 V regulator output; applying 3.3 V to it is unsafe.')

add_heading(doc, '2. Add the real +3.3 V supply', level=2)
add_para(doc, 'The current global +3.3 V symbols power the MCU, display connector, encoder, and interface logic, but no regulator output presently creates that rail.', after=4)
add_number(doc, 'Add the selected +5 V → +3.3 V LDO with its manufacturer-required input and output capacitors.')
add_number(doc, 'Label the LDO output +3.3 V and make that the sole source of the board’s 3.3 V rail.')
add_number(doc, 'After the LDO is added, place the SAMD51 bypass capacitors beside the actual supply pins—not merely elsewhere on the schematic.')

add_heading(doc, '3. Correct USB-present detection', level=2)
add_para(doc, 'USB_PRESENT must determine whether the USB connector is powered, independently of whether the 24 V buck is operating.', after=4)
add_code_block(doc, 'Fused USB VBUS ── 120k ── USB_PRESENT / PA04 ── 180k ── GND\n                                      │\n                                    10 nF\n                                      │\n                                     GND')
add_bullet(doc, 'Take this circuit from VUSB after the USB input fuse, not from the shared +5 V system rail.')
add_bullet(doc, 'At 5.0 V USB VBUS, PA04 receives 3.00 V. At 5.5 V it receives 3.30 V.')
add_bullet(doc, 'The current XC6206-and-divider block should be removed or repurposed; it is not needed for this detector.')

add_heading(doc, '4. Correct the 5 V buck feedback values', level=2)
add_para(doc, 'AP63200 uses a 0.8 V feedback reference. With the currently shown R9 = 169 kΩ and R10 = 30 kΩ, the calculated output is about 5.31 V.', after=4)
add_code_block(doc, 'Recommended nominal 5.0 V feedback values\nR9 (upper): 158 kΩ\nR10 (lower): 30 kΩ\nCalculated VOUT: approximately 5.01 V')

add_heading(doc, 'Reviewed Sections That Are In Good Shape')
good = [
    'VIN_SENSE divider: two 110 kΩ resistors in series over 20.0 kΩ to GND, with 10 nF filter capacitor; PA03 is the correct ADC input.',
    'Main 12 MHz crystal: correctly associated with PA14/XIN0 and PA15/XOUT0, with the two 12 pF load capacitors.',
    'SWD header: reset, PA30/SWCLK, PA31/SWDIO, 3.3 V, and GND are assigned correctly. SWO remains intentionally unconnected on the 48-pin SAMD51G.',
    'Functional assignments: UART on PA16/PA17, buzzer control on PA18, encoder on PA20/PA21/PA27, and relay-condition monitor inputs on PA22/PA23 are organized cleanly.',
    'TFT, MAX3232, buzzer transistor driver, and the EC11 module block are sensibly grouped for continued work.',
]
for item in good:
    add_bullet(doc, item)

doc.add_page_break()
add_heading(doc, 'Next-Pass Checklist')
check = doc.add_table(rows=1, cols=2)
set_table_widths(check, [0.55, 5.95])
check.style = 'Table Grid'
for cell, text in zip(check.rows[0].cells, ['✓', 'Verify before declaring the schematic electrically complete']):
    shade(cell, LIGHT_GOLD)
    set_run(cell.paragraphs[0].add_run(text), size=10, color=GOLD, bold=True)
items = [
    'Correct the custom symbol / core-power block and add all mandated SAMD51 decoupling capacitors.',
    'Add the board’s main 3.3 V LDO and verify its power budget for MCU, TFT, LEDs, and future modules.',
    'Decide and implement USB-to-system power OR-ing, if USB is intended to run the controller rather than merely provide data.',
    'Add the 1 kΩ pull-up from PA30/SWCLK to +3.3 V.',
    'Finish the audio output path, including OPA2340 supply pins and local bypassing.',
    'Resolve intentional unused pins with no-connect flags, then rerun ERC after imported-symbol cleanup.',
    'Inspect the 24 V input protection against the real expected supply and cable/transient environment before layout.',
]
for item in items:
    row = check.add_row()
    shade(row.cells[0], 'F8FAFC')
    set_run(row.cells[0].paragraphs[0].add_run('□'), size=12, color=MUTED)
    set_run(row.cells[1].paragraphs[0].add_run(item), size=9.8)

add_heading(doc, 'Reference Notes')
add_para(doc, 'Microchip SAM D5x/E5x documentation identifies VDDCORE as the internal regulator output and VSW as the inductor connection only for switching mode. The AP63200 family uses a 0.8 V feedback reference. These facts were checked against manufacturer documentation during this inspection.', size=9.5, color=MUTED, after=2)
add_para(doc, 'This document records the current working review. It is not a manufacturing release or a complete electrical design verification.', size=9.5, color=MUTED, italic=True, after=0)

doc.save(OUT)
print(OUT)
