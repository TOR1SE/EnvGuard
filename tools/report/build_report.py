# -*- coding: utf-8 -*-
"""按 2026 秋季课程设计报告模板填写 EnvGuard 课程设计报告。

用法：python tools/report/build_report.py
输入：../../课程设计材料/03_课程设计报告模板_2026秋季.docx
      docs/screenshots/*.png、docs/report_assets/*.png、docs/test-logs/*
输出：交付材料/2024414300214-林苗苗-室内环境监测与智能调节-课程设计报告.docx
      docs/report/2024414300214-林苗苗-室内环境监测与智能调节-课程设计报告.docx
"""
import os
import subprocess
from pathlib import Path

from docx import Document
from docx.enum.table import WD_CELL_VERTICAL_ALIGNMENT, WD_TABLE_ALIGNMENT
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.oxml import OxmlElement
from docx.oxml.ns import qn
from docx.shared import Cm, Pt, RGBColor
from docx.enum.style import WD_STYLE_TYPE
from docx.text.paragraph import Paragraph

ROOT = Path(__file__).resolve().parents[2]              # EnvGuard
WORK = ROOT.parent                                      # QT大项目
TEMPLATE = WORK / "课程设计材料" / "03_课程设计报告模板_2026秋季.docx"
SHOTS = ROOT / "docs" / "screenshots"
ASSETS = ROOT / "docs" / "report_assets"
REPORT_NAME = "2024414300214-林苗苗-室内环境监测与智能调节-课程设计报告.docx"
OUT_DIR = WORK / "交付材料"
OUT_DOCS = ROOT / "docs" / "report"
GITHUB_URL = "https://github.com/TOR1SE/EnvGuard"

LEFT = WD_ALIGN_PARAGRAPH.LEFT
CENTER = WD_ALIGN_PARAGRAPH.CENTER
JUSTIFY = WD_ALIGN_PARAGRAPH.JUSTIFY


# ---------------------------------------------------------------------------
# 基础工具
# ---------------------------------------------------------------------------
def set_run(run, text=None, size=10.5, bold=False, font="宋体", color=None, east_asia=None, italic=False):
    if text is not None:
        run.text = text
    run.font.name = font
    run.font.size = Pt(size)
    run.bold = bold
    run.italic = italic
    if color:
        run.font.color.rgb = RGBColor.from_string(color)
    rPr = run._element.get_or_add_rPr()
    rFonts = rPr.find(qn("w:rFonts"))
    if rFonts is None:
        rFonts = OxmlElement("w:rFonts")
        rPr.append(rFonts)
    rFonts.set(qn("w:ascii"), font)
    rFonts.set(qn("w:hAnsi"), font)
    rFonts.set(qn("w:eastAsia"), east_asia or font)
    return run


def add_para(anchor, text="", size=10.0, bold=False, font="宋体", color=None, align=LEFT, indent=True,
             space_before=0, space_after=1.5, line=1.16, keep_next=False):
    p = anchor.insert_paragraph_before()
    pf = p.paragraph_format
    pf.space_before = Pt(space_before)
    pf.space_after = Pt(space_after)
    pf.line_spacing = line
    if indent:
        pf.first_line_indent = Pt(size * 2)
    p.alignment = align
    if keep_next:
        pf.keep_with_next = True
    if text:
        set_run(p.add_run(), text, size=size, bold=bold, font=font, color=color)
    return p


def add_caption(anchor, text, space_before=2, space_after=8):
    p = anchor.insert_paragraph_before()
    p.alignment = CENTER
    pf = p.paragraph_format
    pf.space_before = Pt(space_before)
    pf.space_after = Pt(space_after)
    pf.line_spacing = 1.15
    set_run(p.add_run(), text, size=9, font="宋体", color="000000")
    return p


def add_figure(anchor, path, caption, width_cm=15.4):
    if not Path(path).exists():
        raise FileNotFoundError(path)
    p = anchor.insert_paragraph_before()
    p.alignment = CENTER
    p.paragraph_format.space_before = Pt(4)
    p.paragraph_format.space_after = Pt(2)
    p.paragraph_format.keep_with_next = True
    p.add_run().add_picture(str(path), width=Cm(width_cm))
    add_caption(anchor, caption, 0, 8)


def add_code_block(anchor, lines, size=8.0, title=None, title_color="000000"):
    p = anchor.insert_paragraph_before()
    pf = p.paragraph_format
    pf.left_indent = Cm(0.35)
    pf.right_indent = Cm(0.25)
    pf.space_before = Pt(3)
    pf.space_after = Pt(6)
    pf.line_spacing = 1.12
    p.alignment = LEFT
    pPr = p._p.get_or_add_pPr()
    shd = OxmlElement("w:shd")
    shd.set(qn("w:val"), "clear")
    shd.set(qn("w:color"), "auto")
    shd.set(qn("w:fill"), "FFFFFF")
    pPr.append(shd)
    pbdr = OxmlElement("w:pBdr")
    for side in ("top", "left", "bottom", "right"):
        e = OxmlElement("w:%s" % side)
        e.set(qn("w:val"), "single")
        e.set(qn("w:sz"), "4")
        e.set(qn("w:space"), "4")
        e.set(qn("w:color"), "000000")
        pbdr.append(e)
    pPr.append(pbdr)
    if title:
        r = p.add_run(title + "\n")
        set_run(r, size=size, bold=True, font="Consolas", east_asia="宋体", color=title_color)
    for i, line in enumerate(lines):
        r = p.add_run(line)
        set_run(r, size=size, font="Consolas", east_asia="宋体", color="000000")
        if i < len(lines) - 1:
            r.add_break()
    return p


def clear_cell(cell):
    for p in list(cell.paragraphs)[1:]:
        p._element.getparent().remove(p._element)
    p = cell.paragraphs[0]
    for r in list(p.runs):
        r._element.getparent().remove(r._element)
    return p


def fill_cell(cell, text, bold=False, size=9, font="宋体", align=LEFT, color=None, space=0.5):
    cell.vertical_alignment = WD_CELL_VERTICAL_ALIGNMENT.CENTER
    lines = str(text).split("\n")
    for idx, line in enumerate(lines):
        p = clear_cell(cell) if idx == 0 else cell.add_paragraph()
        p.alignment = align
        pf = p.paragraph_format
        pf.space_before = Pt(space)
        pf.space_after = Pt(space)
        pf.line_spacing = 1.05
        pf.first_line_indent = Pt(0)
        set_run(p.add_run(), line, size=size, bold=bold, font=font, color=color)


def shade_cell(cell, fill):
    tcPr = cell._tc.get_or_add_tcPr()
    for old in tcPr.findall(qn("w:shd")):
        tcPr.remove(old)
    shd = OxmlElement("w:shd")
    shd.set(qn("w:val"), "clear")
    shd.set(qn("w:color"), "auto")
    shd.set(qn("w:fill"), fill)
    tcPr.append(shd)


def style_table(table, widths_cm, center_cols=None):
    table.alignment = WD_TABLE_ALIGNMENT.CENTER
    table.autofit = False
    for row in table.rows:
        for j, cell in enumerate(row.cells):
            if j < len(widths_cm):
                cell.width = Cm(widths_cm[j])
    # 黑白网格边框，表头白底加粗（不使用任何蓝色底纹）
    tblPr = table._tbl.tblPr
    for old in tblPr.findall(qn("w:tblBorders")):
        tblPr.remove(old)
    borders = OxmlElement("w:tblBorders")
    for edge in ("top", "left", "bottom", "right", "insideH", "insideV"):
        e = OxmlElement("w:%s" % edge)
        e.set(qn("w:val"), "single")
        e.set(qn("w:sz"), "4")
        e.set(qn("w:space"), "0")
        e.set(qn("w:color"), "000000")
        borders.append(e)
    tblPr.append(borders)
    for row in table.rows:
        trPr_r = row._tr.get_or_add_trPr()
        if trPr_r.find(qn("w:cantSplit")) is None:
            trPr_r.append(OxmlElement("w:cantSplit"))
        for j, cell in enumerate(row.cells):
            shade_cell(cell, "FFFFFF")
            if row is table.rows[0]:
                for p in cell.paragraphs:
                    for r in p.runs:
                        r.bold = True
    # 表头跨页重复
    trPr = table.rows[0]._tr.get_or_add_trPr()
    th = OxmlElement("w:tblHeader")
    th.set(qn("w:val"), "true")
    trPr.append(th)


def add_table_before(doc, anchor, rows, widths_cm, caption=None, size=8.3, first_col_bold=False,
                     center_cols=()):
    if caption:
        add_para(anchor, caption, size=9.5, bold=True, align=CENTER, indent=False, space_before=5, space_after=3,
                 keep_next=True)
    table = doc.add_table(rows=len(rows), cols=len(rows[0]))
    table.style = "Table Grid"
    for i, row in enumerate(rows):
        for j, val in enumerate(row):
            align = CENTER if j in center_cols else LEFT
            fill_cell(table.cell(i, j), val, bold=(i == 0) or (first_col_bold and j == 0), size=size, align=align)
    style_table(table, widths_cm)
    anchor._p.addprevious(table._tbl)
    sp = anchor.insert_paragraph_before()
    sp.paragraph_format.space_after = Pt(0)
    sp.paragraph_format.line_spacing = 1.0
    set_run(sp.add_run(), "", size=4)
    return table


def caption_before_table(doc, table, caption):
    p = doc.add_paragraph()
    table._tbl.addprevious(p._p)
    pf = p.paragraph_format
    pf.space_before = Pt(5)
    pf.space_after = Pt(3)
    pf.line_spacing = 1.0
    pf.keep_with_next = True
    pf.first_line_indent = Pt(0)
    p.alignment = CENTER
    set_run(p.add_run(), caption, size=9.5, bold=True, font="宋体", color="000000")


def git_short_hash(keyword):
    try:
        out = subprocess.check_output(["git", "log", "--format=%h", "-1", "--fixed-strings", "--grep=" + keyword],
                                      cwd=str(ROOT)).decode().strip()
        return out or "见 git log"
    except Exception:
        return "见 git log"


def compact_headings(doc):
    for p in doc.paragraphs:
        name = p.style.name if p.style is not None else ""
        if name == "Heading 1":
            p.paragraph_format.space_before = Pt(0)
            p.paragraph_format.space_after = Pt(4)
            p.paragraph_format.line_spacing = 1.0
        elif name == "Heading 2":
            p.paragraph_format.space_before = Pt(7)
            p.paragraph_format.space_after = Pt(2)
            p.paragraph_format.line_spacing = 1.0


def find_para(doc, prefix, nth=0):
    hits = [p for p in doc.paragraphs if p.text.strip().startswith(prefix)]
    if len(hits) <= nth:
        raise RuntimeError("找不到段落: %s" % prefix)
    return hits[nth]


def remove_para(p):
    p._element.getparent().remove(p._element)


def rename_heading(doc, prefix, new_text, size=13, font="黑体"):
    p = find_para(doc, prefix)
    for r in list(p.runs):
        r._element.getparent().remove(r._element)
    set_run(p.add_run(), new_text, size=size, bold=True, font=font)
    p.alignment = LEFT


def replace_hint(doc, prefix, nth=0):
    """删除模板提示段落。"""
    remove_para(find_para(doc, prefix, nth))


def fill_existing_table(table, rows, widths_cm, size=8.5, first_col_bold=False, center_cols=()):
    # rows 数量需与 table 行数一致（可先 add_row）
    for i, row in enumerate(rows):
        for j, val in enumerate(row):
            align = CENTER if j in center_cols else LEFT
            fill_cell(table.cell(i, j), val, bold=(i == 0) or (first_col_bold and j == 0), size=size, align=align)
    style_table(table, widths_cm)


# ---------------------------------------------------------------------------
# 主流程
# ---------------------------------------------------------------------------
def build():
    doc = Document(str(TEMPLATE))
    doc.core_properties.title = "室内环境监测与智能调节系统（EnvGuard）课程设计报告"
    doc.core_properties.author = "林苗苗"
    doc.core_properties.subject = "2026 秋季《Qt 应用程序开发》课程设计"

    t_cover = doc.tables[0]
    t_env = doc.tables[1]
    t_mod = doc.tables[2]
    t_db = doc.tables[3]
    t_proto = doc.tables[4]
    t_thread = doc.tables[5]
    t_test = doc.tables[6]
    t_ai = doc.tables[7]
    t_prompt = doc.tables[8]

    # ======================= 封面 =======================
    cover = {
        1: "室内环境监测与智能调节系统（EnvGuard 室内环境管家）",
        2: "智能家居与环境物联网（题库第 2 题：室内环境监测与智能调节）",
        3: "24 级软件工程（卓越计划）2 班",
        4: "2024414300214",
        5: "林苗苗",
        6: "刘文果",
        7: "软件模拟：独立 TCP 设备模拟器 EnvSim（4 个房间节点，JSON 报文）；未连接真实 ESP32、传感器与摄像头",
        8: "2026 年 12 月 24 日",
    }
    for r, val in cover.items():
        fill_cell(t_cover.cell(r, 0), t_cover.cell(r, 0).text.strip(), bold=True, size=10.5, align=CENTER)
        fill_cell(t_cover.cell(r, 1), val, size=10.5, align=LEFT)
    style_table(t_cover, [3.8, 12.2])
    # 表头保持白底黑框（黑白版）

    # 删除模板“报告填写说明”
    for prefix in ["（本模板中的提示文字为填写说明", "报告填写说明", "• 本报告篇幅不作为单独评分依据", "• 不写长篇背景介绍",
                   "• 关键证据建议包括", "• 每张图、表、日志或代码片段", "• 图表、测试结果、Git记录、AI使用记录"]:
        remove_para(find_para(doc, prefix))

    # 仅“一、设计任务说明”另起一页（封面单独成页），其余章节连续排版以保持紧凑
    for h in ["一、设计任务说明", "二、系统架构设计", "三、系统实现与测试", "四、AI Coding工具使用记录", "五、课程设计总结"]:
        hp = find_para(doc, h)
        first = (h == "一、设计任务说明")
        hp.paragraph_format.page_break_before = first
        hp.paragraph_format.space_before = Pt(4 if first else 14)
        hp.paragraph_format.space_after = Pt(6)

    compact_headings(doc)
    # 清理模板标题中的填写说明
    rename_heading(doc, "2.3 数据模型与持久化设计", "2.3 数据模型与持久化设计", 13)
    rename_heading(doc, "2.4 设备通信与消息协议设计", "2.4 设备通信与消息协议设计", 13)
    rename_heading(doc, "2.5 多线程与异步任务设计", "2.5 多线程与异步任务设计", 13)
    rename_heading(doc, "2.7 Qt界面设计与Model/View组织", "2.7 Qt界面设计与Model/View组织", 13)
    rename_heading(doc, "4.2 关键Prompt与使用过程记录", "4.2 关键Prompt与使用过程记录", 13)
    rename_heading(doc, "4.3 AI生成代码审查与问题分析", "4.3 AI生成代码审查与问题分析", 13)
    # 删除剩余模板提示段
    for prefix in ["根据实际工程用表格说明模块职责", "选择一段使用AI辅助生成或修改过的关键代码", "总结建议控制在半页至1页"]:
        remove_para(find_para(doc, prefix))

    # ======================= 一、设计任务说明 =======================
    # ---- 1.1 ----
    a1 = find_para(doc, "填写内容：项目应用场景")
    add_para(a1, "本文选题来自课程设计题库“智能家居与环境物联网”方向的第 2 题“室内环境监测与智能调节”。项目面向多房间家庭或宿舍场景，"
                 "针对温度、湿度、光照、CO₂ 等环境指标需要持续监测、越限提醒和执行器联动调节的问题，设计并实现了 Qt 桌面客户端"
                 "“室内环境管家（EnvGuard）”，并配套独立 TCP 设备模拟器 EnvSim 生成可追溯的模拟数据。")
    add_para(a1, "Qt 桌面端承担系统核心职责：通过 TCP 网关接入设备节点并解析 JSON 报文；以自绘仪表盘、实时趋势曲线和房间卡片展示各房间环境状态；"
                 "按房间维护阈值并评估告警（带回差防抖与严重等级升级）；依据自动调节策略向风扇、灯光、加湿器下发控制命令，匹配设备应答并反馈执行结果；"
                 "使用 SQLite 保存设备、遥测、阈值、告警与控制记录，支持历史查询与 CSV 导出。")
    add_para(a1, "项目目标与功能边界：实现“设备接入—报文解析—状态同步—告警/策略—命令下发与应答—历史记录”的完整闭环。受课程条件限制，"
                 "设备数据由软件模拟产生（若接入真实 ESP32 节点可复用同一 JSON 协议）；自动调节仅覆盖风扇、灯光补光与加湿器，湿度过高只告警、"
                 "不自动除湿；不涉及摄像头与视觉识别。报告中的界面截图、报文、日志与测试结果均来自本机实际运行。")
    remove_para(a1)
    remove_para(find_para(doc, "【建议控制在半页左右"))

    # ---- 1.2 ----
    a2 = find_para(doc, "列出系统主要功能、输入数据")
    add_para(a2, "系统功能按“输入数据—处理过程—输出结果”梳理如表 1-1 所示，其中标注“拓展”的多房间对比、告警规则与自动调节策略"
                 "对应题库第 2 题的拓展要求，其余为必做功能。")
    remove_para(a2)
    hint2 = find_para(doc, "【建议用功能清单、需求表或一张用例图说明核心需求")
    add_table_before(doc, hint2, [
        ["功能模块", "输入 → 处理 → 输出", "类别"],
        ["设备接入与协议解析", "TCP 字节流 → 按行拆包、JSON 校验、hello 注册、seq 去重 → 设备在线状态与遥测样本", "必做"],
        ["实时监测与可视化", "遥测样本 → DataCache 缓存、自绘仪表盘、面积图、多房间折线图 → 各房间实时指标与状态卡片", "必做"],
        ["阈值配置", "界面编辑（自动开关 + 6 项阈值）→ 合法性校验 → 写入 thresholds 表 → 即时生效并刷新策略", "必做"],
        ["手动控制与反馈", "按钮/开关操作 → 下发 command → 设备 ack/超时 → 指令入库并在界面显示执行结果与往返耗时", "必做"],
        ["告警与回差规则", "遥测 + 阈值 → 越限判定、回差防抖、等级升级 → alarms 记录、页面提示、确认与 CSV 导出", "必做/拓展"],
        ["自动调节策略", "遥测 + 执行器状态 → 温度→风扇、光照→补光、湿度→加湿 → 自动命令（冷却 2 秒）并跟踪应答", "拓展"],
        ["历史数据与导出", "房间/时间筛选 → SQL 条件查询（LIMIT 限量返回） → 环境采样与控制记录表格；CSV 导出（UTF-8 BOM）", "必做"],
        ["通信日志", "全部上下行报文与系统事件 → 环形缓存、方向/类型筛选、暂停 → 表格与格式化原文查看", "必做"],
        ["异常处理", "非法报文、重复报文、参数错误、应答超时、断线/心跳超时、重连 → 拒绝/忽略/失败记录/离线提示", "必做"],
    ], widths_cm=[2.8, 10.8, 2.4], caption="表1-1 系统功能需求与边界", size=8.3, first_col_bold=True, center_cols=(2,))
    remove_para(hint2)

    # ---- 1.3 ----
    env_rows = [
        ["项目项", "具体配置/说明"],
        ["硬件/设备", "软件模拟（未连接真实 ESP32、传感器、执行器与摄像头）；真实设备可选用 ESP32-C3 / ESP32-S3 节点，按同一 JSON 协议接入"],
        ["数据来源", "模拟器 EnvSim：客厅、主卧、书房、厨房 4 个虚拟节点（物理模型 + 厨房 CO₂ 场景脚本）；测试另用 TCP 假设备注入异常报文"],
        ["Qt版本与编译器", "Qt 6.11.2（MinGW 64-bit，含 Widgets / Network / Sql / Charts / Test 模块）；GCC 13.1.0（MinGW 13.1）；CMake 3.30 + Ninja"],
        ["C++标准与操作系统", "C++17；Windows 11"],
        ["第三方库/工具", "C++ 程序无第三方库；辅助工具：Git 2.54、CMake/Ninja、windeployqt、Python 3.13（测试与报告脚本，第三方包仅开发脚本使用，见 README）"],
    ]
    fill_existing_table(t_env, env_rows, [3.6, 12.4], size=8.5, first_col_bold=True)
    caption_before_table(doc, t_env, "表1-2 开发环境与数据来源")
    a3 = find_para(doc, "说明采用软件模拟还是选用真实设备")
    add_para(a3, "模拟器 EnvSim 为独立控制台程序（不依赖客户端进程），每个房间节点使用一个 QTcpSocket 连接客户端 9527 端口，"
                 "先发送 hello 注册，再每 1.2 秒上报 telemetry、每 3 秒发送 heartbeat；收到 command 后校验参数、延迟 70~110 ms 应用执行器状态并回复 ack；"
                 "断线 1.5 秒自动重连。数据生成规则：温度 ΔT = 0.10×(环境温度−当前温度) − 0.22×风扇档位 + 噪声；"
                 "湿度 ΔH = 0.08×(环境湿度−当前湿度) + (加湿器开 ? 0.90 : 0) + 噪声；光照 = 环境光 + 亮度×4.5 lux；"
                 "厨房在第 35~75 秒模拟烹饪使 CO₂ 目标值升高 680 ppm 后回落。完整字段与异常处理见源码包 docs/protocol.md。")
    remove_para(a3)
    remove_para(find_para(doc, "人脸门禁项目须说明测试人脸样本来源"))

    # ---- 1.4 ----
    a4 = find_para(doc, "按需求分析、架构设计、界面开发")
    remove_para(a4)
    hint4 = find_para(doc, "【在此插入开发计划甘特图")
    add_figure(hint4, ASSETS / "gantt.png", "图1-1 开发计划与实际进度甘特图（计划 12-18～12-23 分阶段推进，实际集中在 12-23 完成）", 12.4)
    add_para(hint4, "计划按“需求分析 → 架构与协议设计 → 核心库与模拟器 → 数据引擎与通信管理 → 界面与图表 → 测试与缺陷修复 → 打包与文档”"
                    "分阶段推进，见图 1-1；实际受课程安排影响，编码、测试、截图、打包与文档集中在 12 月 23 日完成，进度较计划滞后，但全部交付物按期完成。",
             space_after=6)
    remove_para(hint4)

    # ======================= 二、系统架构设计 =======================
    # ---- 2.1 ----
    a21 = find_para(doc, "提供系统总体架构图")
    add_para(a21, "系统由设备层（EnvSim 模拟器或可选 ESP32 节点）、Qt 客户端与数据存储三部分组成。Qt 客户端内部按线程与职责分为两层："
                  "主线程负责界面显示、用户交互与异步网络收发（DeviceManager），工作线程 envguard-engine 独占 SQLite 连接并运行规则引擎（Engine / RuleEngine）。"
                  "总体架构与数据流如图 2-1 所示。")
    remove_para(a21)
    hint21 = find_para(doc, "【优先用一张图合并总体架构与数据流")
    add_figure(hint21, ASSETS / "architecture.png", "图2-1 系统总体架构与数据流（① 设备上报 → ② 拆包校验 → ③ 入库与规则评估 → ④ 自动策略建议 → ⑤ 命令下发/应答 → ⑥ 界面刷新）", 13.4)
    add_para(hint21, "一次完整的数据流：① 设备经 TCP 上报 hello / telemetry / heartbeat / ack；② DeviceManager 按行拆包，校验公共字段、遥测范围与 seq，"
                     "重复序号忽略，并更新在线/执行器状态与通信日志；③ 遥测经队列信号送入 Engine，写入 telemetry 表并由 RuleEngine 评估告警（回差 + 等级升级）；"
                     "④ 开启自动调节时 RuleEngine 给出命令建议（如温度 ≥ 上限开风扇 2 档）；⑤ DeviceManager 分配序号下发 command 并启动 3 秒超时定时器，"
                     "设备回 ack 后匹配 ref_seq、计算耗时并交回 Engine 写入 commands 表；⑥ 界面刷新仪表、曲线、房间卡片、反馈、告警与历史数据。"
                     "任一环节异常（非法报文、参数错误、超时、断线）均写入日志并在界面提示。")
    remove_para(hint21)

    # ---- 2.2 ----
    mod_rows = [
        ["模块名称", "主要职责", "输入与输出", "关键类/函数及技术"],
        ["通信接入层（主线程）", "监听 TCP 端口、按行拆包；解析并校验 JSON 报文；hello 注册绑定、seq 去重；命令编号下发、ack 匹配、3 秒超时、断线清理；1 秒看门狗判定心跳离线",
         "输入：TCP 字节流、待发命令；输出：遥测样本、设备状态/在线变化、指令结果、日志帧", "DeviceManager（QTcpServer、QTcpSocket、QTimer）；Protocol::parseLine / applyCommand / build*"],
        ["设备模拟层（独立进程）", "模拟 4 个房间节点（客厅/主卧/书房/厨房）：环境物理演化、执行器状态、命令执行与延迟应答、周期遥测与心跳、断线自动重连",
         "输入：command 报文、命令行参数；输出：hello / telemetry / heartbeat / ack 报文", "EnvSim：SimDevice（stepPhysics、handleCommand、QTimer 周期上报、QTcpSocket）"],
        ["业务逻辑层（规则与协调）", "告警阈值判定、回差防抖与等级升级；自动调节命令建议与冷却；主窗口页面导航、信号路由与跨模块联动",
         "输入：遥测样本、阈值与自动开关；输出：告警变化事件、自动命令建议、界面状态更新", "RuleEngine（evaluateAlarms、evaluateAuto）；MainWindow（buildConnections、onMasterToggleRequested）"],
        ["后台任务/数据处理层（工作线程）", "工作线程内独占 SQLite 连接：遥测入库、指令结果记录、告警增改、阈值保存、告警确认、历史/告警查询、三类 CSV 导出；启动时归档遗留状态",
         "输入：队列信号（遥测、指令结果、查询/导出请求）；输出：持久化记录、*Loaded 查询结果信号、导出完成信号", "Engine（moveToThread；ingestTelemetry、recordCommandResult、queryTelemetry/Commands/Alarms、export*Csv）；Qt SQL（QSQLITE，WAL）"],
        ["界面表示层（主线程）", "六页面展示与交互；可编辑阈值表与代理模型；徽章委托；自绘仪表/开关/卡片与 Qt Charts 曲线；Toast 与指令反馈条",
         "输入：DataCache、各模型数据与查询结果信号；输出：表格/曲线/仪表刷新与用户操作信号", "OverviewPage、RoomPage、StrategyPage、AlarmPage、HistoryPage、CommPage；各 Model + CommFilterProxy + BadgeDelegate；QPainter / Qt Charts"],
    ]
    fill_existing_table(t_mod, mod_rows, [2.7, 4.7, 4.2, 4.4], size=7.9, first_col_bold=True)
    caption_before_table(doc, t_mod, "表2-1 模块划分与职责")
    add_para(find_para(doc, "2.3 数据模型与持久化设计"), "说明：本项目不涉及摄像头与视觉处理，模板中的“后台任务/视觉处理层”一行按实际架构替换为“界面表示层”，使界面层、业务规则层、通信接入层与数据层职责分离（各层仅通过信号槽传递值语义结构体）。", space_before=2, size=9.5, line=1.1, space_after=4)

    # ---- 2.3 ----
    db_rows = [
        ["数据表/文件", "字段/数据项", "类型/格式", "含义与用途"],
        ["devices", "device_id(PK), room, model, firmware, first_seen, last_seen", "TEXT / INTEGER(ms)", "设备注册信息与最近活跃时间"],
        ["telemetry", "id(PK), device_id, room, ts, temperature, humidity, light, co2, seq", "INTEGER / REAL", "环境采样历史；按 (room, ts) 与 ts 建索引，供曲线与历史查询"],
        ["thresholds", "room(PK), temp_high, temp_low, hum_high, hum_low, light_low, co2_high, auto_enabled", "REAL / INTEGER(0/1)", "每个房间 6 项阈值与自动调节开关"],
        ["alarms", "id(PK), ts, room, device_id, metric, kind, level, value, threshold, message, status, acked_at, resolved_at", "INTEGER / REAL / TEXT", "告警记录；status：active（未确认）→ acked（已确认）→ resolved（已恢复）"],
        ["commands", "id(PK), ts, acked_ts, room, device_id, cmd, params, source, reason, status, message, latency_ms", "INTEGER / TEXT", "控制指令记录；source=manual/auto；status=ok/failed/timeout；latency_ms 为往返耗时"],
        ["settings", "key(PK), value", "TEXT", "全局设置，保存自动调节总开关 auto_master"],
        ["CSV 导出文件", "与对应页面查询列一致（时间、房间、指标/指令、状态等）", "UTF-8 带 BOM 文本", "环境采样/控制记录/告警三类导出，逗号与引号转义，可直接用 Excel 打开"],
    ]
    while len(t_db.rows) < len(db_rows):
        t_db.add_row()
    fill_existing_table(t_db, db_rows, [2.3, 5.6, 2.6, 5.5], size=8.1, first_col_bold=True)
    caption_before_table(doc, t_db, "表2-2 数据库表与导出文件")
    remove_para(find_para(doc, "若使用SQLite等数据库，简要提供主要数据表"))
    hint23 = find_para(doc, "【如有必要，插入简化的数据结构图")
    add_para(hint23, "数据表存放在 <程序目录>/data/envmon.db 中，Engine 在工作线程内创建 QSQLITE 连接并启用 WAL、synchronous=NORMAL 与 busy_timeout=3000；"
                     "每个遥测入库与告警评估在同一槽函数内顺序完成。启动初始化即为客厅/主卧/书房/厨房预置默认阈值，后续新房间首次遥测也会自动补插（温度 28/16℃、湿度 80/40%、光照 200 lux、CO₂ 1000 ppm，"
                     "自动调节开启）。程序启动时把上次遗留的未恢复告警归档为 resolved、挂起指令标记为 timeout，避免陈旧状态干扰。")
    remove_para(hint23)

    # ---- 2.4 ----
    proto_rows = [
        ["消息方向", "传输方式", "消息类型", "字段/数据格式", "异常处理"],
        ["设备→Qt（遥测/心跳/事件）", "TCP 9527，NDJSON（一行一条 JSON，UTF-8，单行 ≤64KB）", "hello / telemetry / heartbeat / ack / error",
         "hello：device_id, room, model, fw, ts；telemetry：seq, ts, data{temperature, humidity, light, co2}, actuators{fan, light, humidifier}；heartbeat：seq, ts；ack：seq, ref_seq, cmd, status, code, message, state",
         "解析失败、缺字段、越界、未注册、device_id 不匹配或未知类型：回复 error(BAD_MESSAGE) 并写日志，累计 5 条异常断开连接；seq 不大于已接收序号时忽略；未匹配 ack 忽略；超长行断开"],
        ["Qt→设备（控制/配置）", "TCP 9527，NDJSON", "command / error",
         "command：seq（从 101 递增）, cmd（set_fan / set_light / set_humidifier / ping）, params, ts；error：code, message",
         "设备离线时不发送并记 failed；3 秒未收到 ack 记 timeout 并提示；断线时该设备待应答命令全部记 failed；参数非法回 ack(error, INVALID_PARAM)；未知命令回 ack(error, UNKNOWN_COMMAND)"],
        ["模拟器→Qt（如适用）", "与真实设备完全相同的 TCP + NDJSON 协议，复用同一套 DeviceManager 解析与业务处理流程", "同设备→Qt",
         "与真实设备字段一致；执行器状态在收到命令后更新并随 ack 与后续 telemetry 回传", "参数非法不改执行器状态并回 error ack；重连后 hello 重新注册并重置去重序号"],
    ]
    fill_existing_table(t_proto, proto_rows, [2.5, 2.9, 2.1, 4.6, 3.9], size=8.0, first_col_bold=True)
    caption_before_table(doc, t_proto, "表2-3 通信方式与消息类型")
    remove_para(find_para(doc, "用简洁流程或表格说明通信方式"))
    hint24 = find_para(doc, "【选取1—2组典型上报及控制/应答报文")
    add_para(hint24, "典型遥测上报（设备 → Qt）：seq 为该设备上行报文的单调递增序号，用于去重；data 为四项环境指标；actuators 为当前执行器状态，"
                     "也是自动策略判断“是否需要下发命令”的依据。", space_before=2, space_after=2)
    add_code_block(hint24, [
        '{"type":"telemetry","device_id":"env-living-01","seq":68,"ts":1797994243481,"data":{"temperature":27.3,"humidity":60.8,"light":522,"co2":624},',
        ' "actuators":{"fan":{"on":true,"level":2},"light":{"on":false,"brightness":0},"humidifier":{"on":false}}}',
    ])
    add_para(hint24, "典型控制命令与设备应答（Qt → 设备 → Qt）：Qt 端为书房节点分配命令序号 119 下发 2 档风扇；设备校验参数后延迟回复 ack（本条 command ts=1797994243491、ack ts=1797994243602，ts 差值约 111 ms），"
                     "以 ref_seq 关联命令，并回传执行后的执行器状态快照，Qt 端据此计算往返耗时并刷新界面。", space_before=2, space_after=2)
    add_code_block(hint24, [
        'Qt → 设备  {"type":"command","device_id":"env-study-01","seq":119,"cmd":"set_fan","params":{"level":2},"ts":1797994243491}',
        '设备 → Qt  {"type":"ack","device_id":"env-study-01","seq":70,"ref_seq":119,"cmd":"set_fan","status":"ok","code":"",',
        '           "message":"风扇已设为 2 档","ts":1797994243602,"state":{"fan":{"on":true,"level":2},"light":{"on":false,"brightness":0},"humidifier":{"on":false}}}',
    ])
    remove_para(hint24)

    # ---- 2.5 ----
    thread_rows = [
        ["线程/任务", "执行内容", "启动/停止方式", "与UI或其他模块的通信"],
        ["主线程", "界面显示与用户交互；DeviceManager 异步网络收发、报文解析校验、命令超时与看门狗定时器；曲线与自绘仪表刷新", "程序启动时创建窗口、启动 TCP 监听；closeEvent 中停止网络与定时器后退出", "同线程页面的信号槽直接刷新；通过 Qt::QueuedConnection 向工作线程发送遥测/指令结果/查询请求并接收结果"],
        ["工作线程 envguard-engine（Engine）", "SQLite 写入与查询、告警评估与自动调节策略、CSV 导出（随数据量增长的耗时操作）", "MainWindow 创建 QThread，Engine moveToThread 后 start()，经队列调用 initialize()；退出时 BlockingQueuedConnection 调用 shutdown() 再 quit()/wait()，析构函数兜底停止", "仅通过队列信号槽与主线程交互：telemetryReceived→ingestTelemetry、commandFinished→recordCommandResult、commandRequested→主线程下发、*Loaded/exportFinished→界面；不直接访问任何界面控件"],
        ["其他线程/进程（模拟器 EnvSim）", "物理模型演化、周期上报、命令执行与延迟 ack、断线重连", "作为独立进程由命令行启动/关闭；每个节点断线 1.5 秒后自动重连", "与客户端仅通过 TCP JSON 报文交互，不共享内存"],
    ]
    fill_existing_table(t_thread, thread_rows, [2.7, 4.4, 4.0, 4.9], size=7.9, first_col_bold=True)
    caption_before_table(doc, t_thread, "表2-4 线程与任务划分")
    remove_para(find_para(doc, "说明哪些操作可能耗时"))
    a25 = find_para(doc, "耗时操作") if False else None
    hint25 = find_para(doc, "【在此插入视觉处理流程图") if False else None
    # 模板 2.5 之后没有提示段，这里补充一段说明：插到 2.6 标题之前
    h26 = find_para(doc, "2.6 摄像头/多媒体功能设计")
    add_para(h26, "线程设计要点：可能耗时的操作是 SQLite 写入/查询、CSV 导出与规则批量计算，它们全部位于工作线程 Engine 中；"
                  "主线程的网络 I/O 使用 QTcpSocket 异步信号，不调用 waitFor* 阻塞接口；跨线程参数全部为值语义结构体并已 qRegisterMetaType 注册，"
                  "界面数据（DataCache、各 Model）只在主线程读写。退出时先让工作线程关闭数据库并退出事件循环，再销毁窗口，集成测试也验证了断言失败异常路径下线程可正常回收。",
             space_before=3, size=9.5, line=1.1, space_after=4)

    # ---- 2.6 ----
    h26.text = ""
    set_run(h26.add_run(), "2.6 摄像头/多媒体功能设计（不适用）", size=13, bold=True, font="黑体")
    a26 = find_para(doc, "（选做）说明摄像头或本地图片/视频的输入方式")
    add_para(a26, "本项目未涉及摄像头、视频采集或图像识别功能，本节不适用。全部环境数据由 TCP 模拟器产生，经统一的报文解析、状态更新与业务处理流程进入系统。")
    remove_para(a26)
    remove_para(find_para(doc, "【在此插入视觉处理流程图"))

    # ---- 2.7 ----
    a27 = find_para(doc, "本节为重点内容。说明主界面的信息层次")
    add_para(a27, "信息层次与导航：主窗口采用“左侧固定导航 + 顶部状态栏 + 右侧堆叠页面”布局。左侧导航包含总览看板、房间监控、阈值与策略、告警中心、"
                  "历史数据、通信日志 6 个页面（QButtonGroup 互斥选中），底部信息卡显示在线设备数、TCP 端口与数据库状态；顶部栏显示当前页面标题与副标题、"
                  "自动调节总开关、设备在线胶囊与实时时钟；内容区用 QStackedWidget 承载页面，所有页面以 QVBoxLayout/QHBoxLayout/QGridLayout 组合卡片，"
                  "卡片与表格样式集中定义在 resources/style/app.qss（浅色主题），保证信息层次与视觉风格统一。")
    add_para(a27, "状态指示与操作反馈：在线/离线胶囊、房间卡片状态（舒适 / 自动调节中 / 告警 / 离线）、仪表数值越限变红、告警级别与状态徽章"
                  "（BadgeDelegate 自绘圆角药丸）、指令反馈（绿色“已执行”、红色“执行失败/应答超时”，并显示来源、往返耗时与触发原因）。"
                  "页面间支持联动：点击总览房间卡片跳转对应房间详情，房间页“修改阈值”跳转策略页；新告警、自动/手动指令结果、阈值保存与导出完成"
                  "通过底部浮层 Toast 提示。")
    add_para(a27, "Model/View 组织：所有表格均基于 Model/View，Model 只提供数据与角色，不持有界面控件——ThresholdModel（可编辑阈值表：自动开关 + 6 项数值，"
                  "setData 中调用 validateThresholds 校验，非法值发出 editRejected 并保持原值）、AlarmModel（告警 9 列，已恢复行置灰）、TelemetryModel"
                  "（环境采样 6 列）、CommandsModel（控制指令 9 列，来源与结果用徽章代理）、CommLogModel（最多保留 1500 条环形缓存，暂停时先入待显示缓冲）"
                  "配合 CommFilterProxy（QSortFilterProxyModel 子类）按方向与类型筛选；MainWindow 通过队列信号把查询结果交给页面 setRows，切换筛选条件时"
                  "重新发起查询。表 2-5 汇总了页面与主要 Qt 技术的对应关系。")
    remove_para(a27)
    remove_para(find_para(doc, "【插入必要的界面结构示意及核心页面截图"))
    add_table_before(doc, find_para(doc, "三、系统实现与测试"), [
        ["页面", "信息组织与主要交互", "用到的 Qt 技术"],
        ["总览看板", "4 个 KPI 卡片；选中房间的四项环形仪表（房间下拉切换）；多房间温度对比折线（近 90 秒）；4 张可点击房间卡片", "QPainter 自绘仪表/开关/卡片、Qt Charts QLineSeries、QComboBox、QGridLayout"],
        ["房间监控", "房间选择与在线胶囊；房间级自动开关；2×2 仪表；智能调节状态解读；风扇 0–3 档/灯光开关+亮度/加湿器控制与反馈；近 1 分钟指标面积图（可切换指标，虚线为阈值）", "QSlider、QButtonGroup、SwitchButton、QAreaSeries + QDateTimeAxis/QValueAxis、QMetaObject::invokeMethod"],
        ["阈值与策略", "自动调节总开关与三条策略说明；可编辑阈值表（QTableView + 自定义 Delegate/SpinBox）；保存结果 Toast", "QAbstractTableModel、QStyledItemDelegate、QDoubleSpinBox、合法性校验"],
        ["告警中心", "房间/状态/级别筛选；告警表（级别/状态徽章）；确认选中、全部确认、导出 CSV", "QAbstractTableModel、BadgeDelegate、工作线程 SQL 条件查询筛选、CSV 导出"],
        ["历史数据", "环境采样/控制记录两个标签页；房间与时间范围筛选；4 秒自动刷新；导出 CSV", "QStackedWidget、QAbstractTableModel、QTimer、SQL 条件查询（LIMIT 限量返回）"],
        ["通信日志", "方向/类型筛选；实时报文表（时间、方向、设备/房间、类型、摘要）；暂停/清空；下方格式化 JSON 原文", "QAbstractTableModel、QSortFilterProxyModel、QPlainTextEdit、QJsonDocument"],
    ], widths_cm=[2.2, 8.4, 5.4], caption="表2-5 页面信息组织与 Qt 技术对应", size=7.9, first_col_bold=True)


    # ======================= 三、系统实现与测试 =======================
    a31 = find_para(doc, "建议选择3—5张最能证明核心功能的截图")
    h32 = find_para(doc, "3.2 功能测试与异常测试")
    add_para(h32, "核心功能沿“接入—解析—展示—决策—控制—记录”闭环实现：DeviceManager 与 Protocol 负责接入解析（见 2.4 节）；DataCache 缓存最近 420 个采样点，"
                  "自绘 GaugeWidget 绘制 270° 圆弧仪表，MetricChart 用 QAreaSeries 绘制单指标趋势，MultiRoomChart 用 4 条 QLineSeries 对比房间温度；"
                  "RuleEngine::evaluateAuto 产生自动命令建议，经 Engine → DeviceManager 下发并跟踪 ack。以下 7 张核心截图均来自同一轮真实运行（EnvSim 四房间接入），"
                  "未做后期改数。", size=9.5, line=1.1, space_after=4)
    remove_para(a31)
    remove_para(find_para(doc, "【在此插入核心系统截图"))

    add_figure(h32, SHOTS / "01_overview.png", "图3-1 总览看板：四设备在线、四项环形仪表、多房间温度对比与房间状态卡片", 11.5)
    add_para(h32, "说明：顶部 KPI 显示在线设备 4/4、平均温度 26.8℃、平均湿度 60.1%、未恢复告警 3 条；左下卡片标明各房间温湿度与风扇/灯光/加湿状态，"
                  "证明多房间数据经 TCP 遥测解析后统一刷新到界面。点击任意房间卡片可跳转对应房间监控页。", size=9.5, line=1.1, space_after=3)

    add_figure(h32, SHOTS / "02_room_manual.png", "图3-2 房间监控（手动模式）：风扇 3 档手动下发与执行反馈", 11.5)
    add_para(h32, "说明：关闭客厅“本房间自动调节”后切换为手动控制，点击风扇 3 档；反馈条显示绿色“已执行：风扇已设为 3 档”，"
                  "并记录手动来源与往返耗时 97 ms（11:02:14）；右下近 1 分钟温度曲线与红色阈值虚线（28℃）来自 Qt Charts QAreaSeries。", size=9.5, line=1.1, space_after=3)

    add_figure(h32, SHOTS / "03_room_auto.png", "图3-3 房间监控（自动模式）：主卧补光与加湿器回差自动调节", 11.5)
    add_para(h32, "说明：本房间自动调节开启时风扇/灯光/加湿器控件锁定并显示橙色提示横幅；主卧光照低于 200 lux 时已自动补光至 80%（图中保持 80%，当前照度 448 lux），"
                  "湿度升至 45.0% 回差线时自动关闭加湿器，绿色反馈显示“加湿器已关闭、往返 115 ms”，验证自动策略与应答闭环。", size=9.5, line=1.1, space_after=3)

    add_figure(h32, SHOTS / "04_strategy.png", "图3-4 阈值与策略：自动调节总开关、三条策略说明与可编辑阈值表", 11.5)
    add_para(h32, "说明：顶部总开关可一键启停全局自动调节，下方卡片给出温度→风扇、光照→补光、湿度→加湿三条策略及回差参数；"
                  "阈值表由 ThresholdModel + ThresholdDelegate（QDoubleSpinBox）提供双击编辑，合法性校验不通过时拒绝保存并提示，合法值即时写入 SQLite thresholds 表。", size=9.5, line=1.1, space_after=3)

    add_figure(h32, SHOTS / "12_alarms_co2.png", "图3-5 告警中心：厨房 CO₂ 1399 ppm 严重告警、回差恢复与确认状态", 11.5)
    add_para(h32, "说明：共 11 条告警记录，厨房 CO₂ 达 1399 ppm（≥ 上限 1000+300 ppm）被升级为“严重”告警；多条温度/湿度/光照告警在回到回差线内侧后自动变为“已恢复”，"
                  "级别与状态列由 BadgeDelegate 绘制徽章，底部状态栏说明“未确认 → 已确认 → 已恢复”流转规则。", size=9.5, line=1.1, space_after=3)

    add_figure(h32, SHOTS / "06_history_telemetry.png", "图3-6 历史数据（环境采样标签）：按房间与时间筛选的采样明细与 CSV 导出", 11.5)
    add_para(h32, "说明：环境采样页展示从 SQLite telemetry 表按房间与时间范围查询的原始采样（温度/湿度/光照/CO₂），"
                  "底部状态栏显示“环境采样 176 条（显示最近 176 条），最多显示最近 500 条”，页面可见时每 4 秒自动刷新，右上角可导出 CSV。", size=9.5, line=1.1, space_after=3)

    add_figure(h32, SHOTS / "07_history_commands.png", "图3-7 历史数据（控制记录标签）：指令来源、耗时、触发原因与设备应答", 11.5)
    add_para(h32, "说明：表格数据由工作线程从 SQLite 按房间与时间范围限量查询返回（LIMIT 最多 500 条），每 4 秒自动刷新；"
                  "同一列表中可对照手动指令（触发说明为“房间监控页手动操作”）与自动策略指令（写明温度/湿度触发原因）的结果和耗时，右上角支持导出 CSV。", size=9.5, line=1.1, space_after=4)

    # ---- 3.2 ----
    a32 = find_para(doc, "至少提供5个测试用例")
    add_para(a32, "测试分为单元测试（tests/tst_core.cpp，26 项）、集成测试（tests/tst_integration.cpp，6 项）与端到端测试（tools/e2e_test.py，39 项断言），"
                  "覆盖正常流程、异常报文、参数错误、应答超时、断线/心跳超时、自动闭环、阈值校验、CSV 导出与重启恢复。表 3-1 摘录 10 组代表性用例，"
                  "完整用例与日志见 docs/test_plan.md、docs/test-logs/。")
    remove_para(a32)
    test_rows = [
        ["编号", "测试条件/输入", "操作步骤", "预期结果", "实际结果与证据"],
        ["T01", "新设备 hello + 舒适遥测（25℃ / 55% / 400 lux / 600 ppm）", "连接端口→注册→上报遥测", "设备上线；遥测字段正确入库；自动初始化默认阈值；无告警、无自动命令", "通过。e2e T01.1~T01.7（7 项断言）；tst_integration 步骤 1"],
        ["T02", "异常报文：非法 JSON、缺少 humidity、humidity=150（越界）", "依次发送异常报文后再发一条正常遥测", "每条异常返回 error(BAD_MESSAGE) 且不入库；连接保持可用", "通过。e2e T02.1~T02.5；日志“遥测字段 humidity=150.0 超出合理范围 [0, 100]”"],
        ["T03", "未 hello 发遥测；重复 seq=2（字段合法）；ack ref_seq=99999", "分别发送并查询数据库与日志", "未注册被拒绝；重复遥测忽略且不告警；未匹配 ack 忽略；连接仍可用", "通过。e2e T03 / T04；日志含“重复遥测 seq=2…已忽略”"],
        ["T04", "客厅关闭房间自动，界面点击风扇 3 档", "触发手动控制→假设备收到命令→回复 ack ok", "commands 记 manual/ok 与耗时；界面绿色“已执行：风扇已设为 3 档”", "通过。tst_integration 步骤 2（51 ms）；运行界面实测往返 97 ms（图 3-2）"],
        ["T05", "设备返回 ack error(INVALID_PARAM)；设备收到命令不应答", "分别触发命令并观察反馈", "失败记 failed 且 message 含错误码；3 秒后记 timeout；界面红色提示", "通过。tst_integration 步骤 3/4；e2e T07（实测 3.06 s）"],
        ["T06", "设备断开 TCP；同 device_id 重连且序号从 1 开始；设备静默 6.5 s", "断开/重连/静默等待看门狗", "断线立即离线并禁用控制按钮；重连不误判重复；静默约 6.5 s 判定心跳超时，恢复上报后重新在线", "通过。e2e T08/T09（6.67 s）；tst_integration 步骤 5"],
        ["T07", "自动闭环：29.5℃ 风扇关 → 27.4℃ → 冷却 2 s 后 27.1℃；主卧加湿循环", "上报遥测并对自动命令回 ack", "自动下发 2 档并产生高温告警；回差带不重复下发、告警恢复；27.1℃ 自动关风扇；主卧 45% 自动关加湿", "通过。e2e T05（8 项断言）；图 3-3"],
        ["T08", "阈值上限改 17.0（当前下限 16.0）再改 30.0", "ThresholdModel::setData 编辑后查询数据库", "low<high 不满足时拒绝并保留原值；合法值写库并立即生效", "通过。日志“温度下限需至少比上限低 1℃”；tst_integration guiWorkflow"],
        ["T09", "确认选中告警；导出环境/指令/告警三类 CSV", "点击确认与导出按钮后检查表状态与文件头", "未确认告警状态变 acked；CSV 含 UTF-8 BOM，逗号/引号正确转义", "通过。tst_integration csvExportAndValidation"],
        ["T10", "遗留 active 告警与 pending 指令后重启引擎；按房间/时间筛选查询", "shutdown 后重新 initialize 并调用查询接口", "遗留告警归档为 resolved，挂起指令置 timeout；筛选返回对应记录", "通过。tst_integration restartRecovery / queryAndFilter"],
    ]
    while len(t_test.rows) < len(test_rows):
        t_test.add_row()
    fill_existing_table(t_test, test_rows, [1.0, 3.3, 2.8, 4.0, 4.9], size=7.7, first_col_bold=True, center_cols=(0,))
    caption_before_table(doc, t_test, "表3-1 功能与异常测试用例")
    a32b = find_para(doc, "3.3 设备接入或模拟运行验证")
    add_para(a32b, "测试结论：Release 构建下 tst_core 26 passed / 0 failed、tst_integration 6 passed / 0 failed；e2e_test.py 39 / 39 通过。"
                   "失败用例在修正过程中均保留定位记录（见第四章 4.3）。", space_before=3, size=9.5, line=1.1, space_after=4)

    # ---- 3.3 ----
    a33 = find_para(doc, "真实硬件项目：选取能证明设备连接")
    add_para(a33, "模拟运行证据一（客户端界面与原始报文，图 3-8）：通信日志页实时记录共 330 条上下行报文。选中客厅节点 env-living-01 的一条下发指令"
                  "（11:02:40.637，类型为“指令”，摘要 seq=125 set_fan {\"level\":2}），下方报文原文显示格式化 JSON；列表紧随其后即设备回传的应答"
                  "（11:02:40.730，ref_seq=125，执行成功）。", space_after=2)
    remove_para(a33)
    hint33 = find_para(doc, "【在此插入1—2组关键运行证据")
    add_figure(hint33, SHOTS / "08_comm_log_command.png", "图3-8 通信日志与原始 JSON：客厅 command（seq=125）下发及对应 ack 报文", 11.5)
    add_para(hint33, "模拟运行证据二（同一次运行的模拟器终端输出、SQLite 入库记录与异常测试日志，三方互证）：以下模拟器行摘自 docs/test-logs/simulator_capture_1102.log"
                     "（原样摘自 11:02 截图运行记录），客户端收到/发出的时刻与图 3-8 列表时间戳、SQLite commands 表的 ts/latency_ms 一一对应。", space_before=2, space_after=2)
    add_code_block(hint33, [
        "# 1) EnvSim 模拟器输出（simulator_capture_1102.log，与图 3-8 同一进程运行）",
        '[11:02:40.638] [客厅|env-living-01] ← 收到命令 seq=125 set_fan {"level":2} → 参数校验通过',
        "[11:02:40.729] [客厅|env-living-01] → 发送应答 ref_seq=125 成功：风扇已设为 2 档 | 当前执行器：风扇 2 档 · 灯光 关 · 加湿 关",
        "",
        "# 2) SQLite commands 表对应记录（同一运行目录 envmon.db 查询结果）",
        'room=客厅 | cmd=set_fan | params={"level":2} | source=auto | status=ok | latency_ms=93 | message=风扇已设为 2 档',
        "触发原因=温度 28.0℃ 达到上限 28.0℃，开启风扇 2 档；ts=11:02:40.637，acked_ts=11:02:40.730（差值 93 ms）",
        "",
        "# 3) 异常与自动闭环日志（e2e_test.py 运行时 docs/test-logs/e2e_app_runtime.log 摘录，省略日期前缀）",
        "[11:00:40.058] [WARN] [提示] 协议错误：遥测字段 humidity=150.0 超出合理范围 [0, 100]",
        "[11:00:40.423] [WARN] [协议] 测试A 重复遥测 seq=2（<= 已接收序号 2），已忽略",
        "[11:00:42.126] [WARN] [告警] 触发 测试A 温度 29.5℃ 超过上限 28.0℃",
        "[11:00:42.172] [INFO] [命令] 测试A 风扇→2 档 自动策略 状态=已执行 耗时=44ms 说明=风扇已设为 2 档",
        "[11:00:43.031] [INFO] [告警] 恢复 测试A 温度",
        "[11:00:44.562] [INFO] [命令] 测试A 风扇→关闭 自动策略 状态=已执行 耗时=31ms 说明=风扇已关闭",
    ], size=7.4)
    add_para(hint33, "证据自证结论：客户端 11:02:40.637 下发命令，模拟器 1 ms 后（.638）收到，.729 发出 ack，客户端 .730 收到，"
                     "SQLite 记录 latency_ms=93，时间差与入库耗时完全一致；且该条命令 source=auto、触发原因为 28.0℃ 越上限，证明自动闭环并非界面模拟数值。"
                     "异常日志同时证明非法字段被拒绝、重复序号被去重、越限触发告警与回差恢复均留有可追溯记录。", space_before=2, size=9.5, line=1.1, space_after=4)
    remove_para(hint33)

    # ---- 3.4 ----
    a34 = find_para(doc, "建议不少于15次有效提交")
    try:
        commit_cnt = subprocess.check_output(["git", "rev-list", "--count", "HEAD"], cwd=str(ROOT)).decode().strip()
    except Exception:
        commit_cnt = "20+"
    add_para(a34, "项目使用 Git 进行版本管理（源码包保留完整 .git 目录），并同步托管于公开仓库 %s 。截至本报告生成共 %s 次有效提交，"
                  "按“工程骨架→协议规则→模拟器→数据引擎与通信→界面组件→页面联调→测试补强→文档与工具”逐步推进，"
                  "提交信息对应真实改动，并按阶段分批次推送至 GitHub（图 3-9 为 git log 摘要，图 3-10 为 GitHub 仓库提交历史页面截图）。" % (GITHUB_URL, commit_cnt))
    remove_para(a34)
    hint34 = find_para(doc, "【在此插入Git提交历史截图或精简日志")
    add_figure(hint34, ASSETS / "git_history.png", "图3-9 Git 提交历史摘要（git log：提交哈希、时间与中文提交说明）", 11.5)
    add_figure(hint34, ASSETS / "github_commits.png", "图3-10 GitHub 仓库提交历史页面截图（TOR1SE/EnvGuard，main 分支，作者林苗苗，12-23～12-24 持续提交与修复记录）", 12.6)
    h_fix = git_short_hash("补入 Engine")
    h_demo = git_short_hash("演示录制")
    add_para(hint34, "关键提交说明：① 90a7c82 初始化 Qt 工程、实现报文协议与阈值规则，随后用单元测试固定协议解析、告警回差与自动策略；"
                     "② 713eb8e 加入独立 TCP 设备模拟器，使链路可复现；③ 4aebdf6 接入数据引擎与通信管理；④ 2790115 完成六个页面与主窗口并首次端到端联调；"
                     "⑤ d6df7cf 加入端到端与 C++ 集成测试；⑥ 3524f8c 消除 Qt 弃用接口告警，Release 构建零警告。", space_before=2, space_after=2)
    add_para(hint34, "修复与迭代痕迹：%s 修复 .gitignore 中“data/”误把源码目录 src/data/ 一并忽略的问题，补入此前未跟踪的 Engine 数据引擎源码（engine.cpp/engine.h），"
                     "并随后用干净克隆目录重新构建验证；%s 为截图驱动增加 --demo 演示时间表与逐帧抓取，补充录制与视频合成脚本；"
                     "后续提交完成报告黑白排版、证据编号核对与提交包整理，体现持续修改而非一次性导入。" % (h_fix, h_demo), space_after=5)
    remove_para(hint34)

    # ======================= 四、AI Coding 工具使用记录 =======================
    ai_rows = [
        ["AI工具名称", "版本/平台", "使用环节与用途", "本人审查/修改方式"],
        ["ChatGPT", "未使用", "—", "—"],
        ["DeepSeek", "DeepSeek-V4.1-Flash（经 WorkBuddy 桌面端调用）", "需求拆解与功能清单；协议字段与模块划分建议；核心库、模拟器、数据引擎、界面页面与测试/文档初稿；错误定位与修复建议",
         "逐项编译并运行单元测试、集成测试与端到端脚本验证；结合真实运行截图迭代界面；对不合理的策略（补光自动关灯振荡）、校验顺序、日志缺失等问题自行修改；全部改动通过 Git 提交留存"],
        ["GitHub Copilot/Cursor等", "未使用", "—", "—"],
        ["其他（WorkBuddy 桌面端）", "WorkBuddy（AI 编码代理）", "调用本机 Qt/CMake/Ninja 工具链完成编译；运行测试脚本与截图驱动；批量整理测试日志与报告图表素材",
         "核对每次编译/测试输出与日志，失败即定位修复并回归；报告中的代码、截图、日志与测试结果均对应真实运行产物"],
    ]
    fill_existing_table(t_ai, ai_rows, [2.6, 3.0, 5.3, 5.1], size=8.1, first_col_bold=True)
    caption_before_table(doc, t_ai, "表4-1 AI 工具使用情况")
    remove_para(find_para(doc, "如实填写使用过的AI工具及用途"))

    prompt_rows = [
        ["序号", "Prompt或任务描述", "AI输出摘要", "本人修改、验证与理解"],
        ["1", "根据任务书与题库第 2 题，确定满足“至少 3 类 Qt 模块 + 可验证通信链路”的功能边界与模块划分",
         "建议 TCP NDJSON 协议、独立模拟器、工作线程 Engine 与三层架构；列出告警回差、自动策略与 6 个页面",
         "采纳整体架构；把高湿联动收敛为“低湿加湿 + 高湿仅告警”，补光改为只自动开不自动关，并写入单元测试 autoPolicyLight 验证"],
        ["2", "设计设备与 Qt 端的 JSON 报文格式，覆盖注册、遥测、心跳、命令、应答与异常",
         "给出 hello/telemetry/heartbeat/ack/command/error 六类报文及 seq/ref_seq 关联规则",
         "采纳并补充 seq 去重、参数整型/范围校验、单行 64KB 上限与重连序号重置；整理为 docs/protocol.md 并用于编码"],
        ["3", "实现浅色主题界面：总览仪表盘 + 多房间曲线 + 房间卡片，房间页含控制反馈，表格用 Model/View",
         "生成 QSS、自绘仪表/开关/卡片、Qt Charts 图表、五个数据模型与六个页面的初稿代码",
         "按真实截图迭代：修复锁定标签与标题重叠、图例顺序、类型列换行、提示气泡遮挡；用 tst_integration 验证界面调用与数据库一致性"],
        ["4", "设计正常/异常/超时/断线测试，并给出可核验证据",
         "给出 tst_core 26 项、tst_integration 集成测试与 Python 假设备 E2E 脚本",
         "实际运行；修正重复报文用例温度越界、补充去重日志、修正 QLatin1String 处理中文的问题，最终 39/39 通过"],
    ]
    fill_existing_table(t_prompt, prompt_rows, [0.9, 3.4, 5.0, 6.7], size=7.9, first_col_bold=True, center_cols=(0,))
    caption_before_table(doc, t_prompt, "表4-2 关键 Prompt 与采用情况")
    # 清理第 4 行占位符（模板原 1 行示例 + 3 空行，已全部覆盖）

    # ---- 4.3 ----
    p1_title = find_para(doc, "问题1：涉及的文件/函数")
    set_run_para_text(p1_title, "问题1：Qt Charts 启动警告与界面迭代问题（src/ui/charts.cpp、roompage.cpp、commpage.cpp）", 10.5, True)
    f1 = find_para(doc, "【请在此填写。】", 0)
    add_para(f1, "AI 初稿在 MetricChart 构造函数中先调用 m_area->attachAxis(m_axisX/m_axisY)，再调用 m_chart->addSeries(m_area)，阈值虚线 m_thresholdSeries 也是同样顺序。"
                 "实际启动客户端后，日志立刻出现 4 条“QWARN Series not in the chart. Please addSeries to chart first.”——Qt Charts 要求序列先加入图表才能绑定坐标轴。")
    add_para(f1, "定位过程：查看 logs/envmon.log 发现警告集中在窗口构建阶段，对照 Qt Charts 头文件与示例确认调用顺序错误。修改为先 addSeries() 再 attachAxis()，"
                 "并把阈值线的 setVisible(false) 移到加入图表之后。随后在首轮截图复盘中又发现三处界面问题并一并修改：房间页“自动调节中，手动控制已锁定”标签与卡片标题重叠，"
                 "改为头部下方独立整行横幅；通信日志类型列文字过长在 36px 行高内折行被裁切，改为“注册/遥测/心跳/应答/指令/错误”短标签；"
                 "截图时随机弹出的自动调节提示气泡遮挡底部卡片，在 showToast() 中增加取证环境变量 ENVGUARD_SILENT_TOAST 抑制浮层（不影响日志与业务）。")
    add_para(f1, "验证结果：重新启动后日志不再出现该警告；重新执行截图脚本得到 12 张排版正常的界面图（图 3-1～图 3-8）；tst_integration 与 e2e 测试全部通过。")
    remove_para(f1)

    p2_title = find_para(doc, "问题2：涉及的文件/函数")
    set_run_para_text(p2_title, "问题2：E2E 测试暴露的重复报文校验顺序与日志缺失（src/net/devicemanager.cpp、tools/e2e_test.py）", 10.5, True)
    f2 = find_para(doc, "【请在此填写。】", 0)
    add_para(f2, "AI 初稿的 handleTelemetry() 中，字段范围校验位于 seq 去重之前，且去重分支与 handleAck() 的未匹配应答分支只发出界面日志帧 frameLogged，没有写入文件日志。"
                 "端到端测试首轮结果为 37/39：T03.1b“日志记录重复报文”和 T03.2“未匹配 ack”失败。")
    add_para(f2, "定位过程：先查看运行日志，发现测试构造的“重复报文”温度为 99℃，在范围校验阶段就被拒绝（日志为“temperature=99.0 超出合理范围”），根本没有进入去重分支；"
                 "再读源码确认去重与未匹配 ack 只更新界面通信日志，因此按文件日志断言必然失败。此外还发现测试代码用 QLatin1String(\"测试Z\") 比较中文，"
                 "UTF-8 字节被按 Latin-1 解释导致比较恒假，使集成测试第 7 步误报“策略表未包含新房间行”。")
    add_para(f2, "修改方法：把重复报文用例改为字段合法的 seq=2（温度 25.8℃）真正命中去重分支；在重复遥测、重复心跳、未匹配 ack 分支补充 qWarning 文件日志；"
                 "测试断言改为匹配实际提示文本；测试中的中文比较统一改为 QStringLiteral；同时确认 hello 注册时执行 m_lastSeq.remove(deviceId)，"
                 "保证重连后序号从 1 重新开始不会被误判为重复（由 e2e T08.4 验证）。")
    add_para(f2, "验证结果：重跑 e2e_test.py 39/39 通过（docs/test-logs/e2e_test_output.txt，日志见 e2e_app_runtime.log）；tst_integration 6 passed / 0 failed（含重启恢复与查询筛选）；"
                 "Release 构建下同样全部通过。")
    remove_para(f2)

    # ---- 4.4 ----
    f4 = find_para(doc, "【请在此填写。】", 0)
    add_para(f4, "关键代码一：RuleEngine::evaluateAuto()（src/core/ruleengine.cpp）。输入为一条遥测、该房间阈值、总开关与当前时间，输出零到多条命令建议 CommandProposal。"
                 "逻辑：总开关或房间自动关闭时返回空；距上次建议不足 2000 ms 返回空（冷却）；温度 ≥ 上限+2℃ 期望 3 档、≥ 上限 期望 2 档、≤ 上限−0.8℃ 关闭，"
                 "回差带内保持当前档位，期望与当前不同才生成 set_fan；光照低于下限且灯未开或亮度不足 80 时生成 set_light{on:true, brightness:80}，不自动关灯；"
                 "湿度 ≤ 下限开加湿、≥ 下限+5% 关加湿。阈值经 validateThresholds 保证 low<high，命令是否生效由 ack 与后续遥测确认。本人修改了两点："
                 "冷却时间只在产生建议后更新；阈值保存与总开关变化时调用 resetAutoCooldown()，让新策略立即生效。")
    add_para(f4, "关键代码二：DeviceManager::sendCommand() 与 finishPending()（src/net/devicemanager.cpp）。sendCommand 先检查在线与套接字状态，离线直接生成 failed 结果与日志帧；"
                 "在线则分配从 101 递增的 seq，用 Protocol::buildCommand 发送，并把含单次 QTimer（3000 ms）的 PendingCommand 存入 m_pending。收到 ack 后按 ref_seq 取出命令、"
                 "停止定时器并按 now−sentMs 计算耗时：ok 时用 ack.state 覆盖执行器状态；error 时把错误码拼入 message；超时由 onPendingTimeout 记 timeout；断线由 "
                 "failPendingForDevice 把未完成命令置 failed。线程方面，Engine 经 moveToThread 运行在 envguard-engine 线程并在 initialize() 内创建 SQLite 连接；跨线程全部显式 "
                 "Qt::QueuedConnection，自定义结构体在 main.cpp 注册元类型；关闭时 closeEvent 先以 BlockingQueuedConnection 调用 shutdown() 再 quit()/wait()，析构函数兜底，"
                 "避免 QThread 仍在运行导致进程 abort。")
    remove_para(f4)

    # ======================= 五、总结 =======================
    f5 = find_para(doc, "【请在此填写。】", 0)
    add_para(f5, "本项目按题库第 2 题完成了桌面客户端 EnvGuard 与独立模拟器 EnvSim：实现 4 房间设备接入、JSON 校验、实时仪表与多房间曲线、可编辑阈值、"
                 "带回差与等级升级的告警、风扇/补光/加湿自动调节与手动控制反馈、通信日志原文查看、SQLite 持久化与 CSV 导出；Release 构建零警告，"
                 "单元测试 26 项、集成测试 6 项、端到端断言 39 项全部通过，并完成 windeployqt 独立运行验证。")
    add_para(f5, "主要难点与解决：① 通信健壮性——用注册绑定、范围校验、seq 去重（重连重置）、命令超时、断线清理与心跳看门狗覆盖异常场景，并以假设备脚本逐项验证；"
                 "② 线程解耦——SQLite 写入/查询、规则评估与导出全部放在工作线程，跨线程只传已注册元类型的值语义结构体，界面不卡顿也不跨线程访问控件；"
                 "③ 控制稳定性——用回差带、2 秒冷却与“补光只开不关”避免执行器频繁启停，主卧湿度曲线清晰呈现 40%~45% 的回差循环。")
    add_para(f5, "体会与改进：Model/View、信号槽与 Qt Charts 能较快构建层次清晰的桌面管理界面，但 AI 生成的代码必须经过编译、运行与测试验证——"
                 "Charts 初始化顺序、定时器精度、校验顺序、日志缺失与中文字符串比较等问题都是通过日志和失败用例定位修正的。后续可接入真实 ESP32 节点验证同一协议、"
                 "增加除湿执行器与多节点聚合、扩展能耗统计报表与更多故障注入场景。")
    remove_para(f5)

    # 全篇黑白统一处理：标题样式与全部文字设为黑色、所有底纹设为纯白，消除模板自带蓝色标题/蓝色底纹
    for st in doc.styles:
        if st.type == WD_STYLE_TYPE.PARAGRAPH and (st.name.startswith("Heading") or st.name.startswith("标题")):
            st.font.color.rgb = RGBColor(0, 0, 0)
    for p_el in doc.element.body.iter(qn("w:p")):
        p_obj = Paragraph(p_el, doc)
        p_name = p_obj.style.name if p_obj.style is not None else ""
        for r in p_obj.runs:
            r.font.color.rgb = RGBColor(0, 0, 0)
            if p_name.startswith("Heading"):
                rPr = r._element.get_or_add_rPr()
                rFonts = rPr.find(qn("w:rFonts"))
                if rFonts is None:
                    rFonts = OxmlElement("w:rFonts")
                    rPr.append(rFonts)
                rFonts.set(qn("w:ascii"), "黑体")
                rFonts.set(qn("w:hAnsi"), "黑体")
                rFonts.set(qn("w:eastAsia"), "黑体")
    for shd in doc.element.body.iter(qn("w:shd")):
        shd.set(qn("w:fill"), "FFFFFF")
        shd.set(qn("w:color"), "auto")
        shd.set(qn("w:val"), "clear")

    # 保存
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    OUT_DOCS.mkdir(parents=True, exist_ok=True)
    out1 = OUT_DIR / REPORT_NAME
    out2 = OUT_DOCS / REPORT_NAME
    doc.save(str(out1))
    doc.save(str(out2))
    print("saved:", out1)
    print("saved:", out2)


def set_run_para_text(p, text, size=10.5, bold=False):
    for r in list(p.runs):
        r._element.getparent().remove(r._element)
    set_run(p.add_run(), text, size=size, bold=bold, font="宋体")
    p.alignment = LEFT


if __name__ == "__main__":
    build()
