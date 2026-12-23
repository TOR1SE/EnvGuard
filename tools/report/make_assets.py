# -*- coding: utf-8 -*-
"""生成课程设计报告所需图表：甘特图、系统架构与数据流图、Git 提交历史图。

用法：python tools/report/make_assets.py
输出：docs/report_assets/{gantt.png, architecture.png, git_history.png}
"""
import os
import subprocess
from datetime import datetime, timedelta
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import matplotlib.dates as mdates
from matplotlib.patches import FancyBboxPatch, FancyArrowPatch
from matplotlib.font_manager import FontProperties
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "docs" / "report_assets"
OUT.mkdir(parents=True, exist_ok=True)

FONT_REG = r"C:\Windows\Fonts\msyh.ttc"
FONT_BOLD = r"C:\Windows\Fonts\msyhbd.ttc"
fp_reg = FontProperties(fname=FONT_REG)
fp_bold = FontProperties(fname=FONT_BOLD)


def make_gantt():
    tasks = [
        ("需求分析与选题确认", "12-18", 2.0, "12-23 08:30", 30),
        ("架构设计与协议定义", "12-20", 1.0, "12-23 09:00", 55),
        ("核心协议与规则引擎", "12-20", 1.0, "12-23 09:20", 55),
        ("设备模拟器 EnvSim", "12-21", 1.0, "12-23 09:40", 55),
        ("数据引擎与通信管理", "12-21", 1.0, "12-23 10:00", 50),
        ("界面与图表开发", "12-21", 2.0, "12-23 10:10", 115),
        ("测试与缺陷修复", "12-22", 2.0, "12-23 12:10", 70),
        ("截图取证与 Release 打包", "12-23", 1.0, "12-23 13:30", 40),
        ("报告撰写与演示视频", "12-23", 1.0, "12-23 14:10", 55),
    ]
    year = 2026

    def parse_plan(s):
        m, d = s.split("-")
        return datetime(year, int(m), int(d))

    def parse_actual(s):
        md, hm = s.split(" ")
        m, d = md.split("-")
        hh, mm = hm.split(":")
        return datetime(year, int(m), int(d), int(hh), int(mm))

    fig, ax = plt.subplots(figsize=(10.6, 5.4), dpi=180)
    n = len(tasks)
    for i, (name, pstart, pdays, astart, aminutes) in enumerate(tasks):
        y = n - 1 - i
        ps = parse_plan(pstart)
        pe = ps + timedelta(days=pdays)
        ax.barh(y + 0.17, pe - ps, left=ps, height=0.30, color="#93C5FD", edgecolor="#60A5FA", linewidth=0.6,
                label="计划进度" if i == 0 else None)
        a_s = parse_actual(astart)
        a_e = a_s + timedelta(minutes=aminutes)
        ax.barh(y - 0.17, a_e - a_s, left=a_s, height=0.30, color="#F59E0B", edgecolor="#D97706", linewidth=0.6,
                label="实际进度" if i == 0 else None)

    ax.set_yticks(range(n))
    ax.set_yticklabels([t[0] for t in tasks][::-1], fontproperties=fp_reg, fontsize=9.5)
    ax.set_xlim(datetime(year, 12, 18), datetime(year, 12, 24))
    ax.xaxis.set_major_locator(mdates.DayLocator(interval=1))
    ax.xaxis.set_major_formatter(mdates.DateFormatter("%m-%d"))
    for label in ax.get_xticklabels():
        label.set_fontproperties(fp_reg)
        label.set_fontsize(9)
    ax.grid(axis="x", linestyle="--", color="#CBD5E1", linewidth=0.6, alpha=0.8)
    ax.set_axisbelow(True)
    for spine in ["top", "right"]:
        ax.spines[spine].set_visible(False)
    ax.spines["left"].set_color("#94A3B8")
    ax.spines["bottom"].set_color("#94A3B8")
    ax.tick_params(colors="#475569")
    ax.set_title("EnvGuard 课程设计开发计划与实际进度（2026 年 12 月）", fontproperties=fp_bold, fontsize=13,
                 color="#0F172A", pad=12, loc="left")
    leg = ax.legend(loc="upper right", prop=fp_reg, fontsize=9, frameon=True, framealpha=0.95)
    leg.get_frame().set_edgecolor("#CBD5E1")
    fig.text(0.012, 0.015,
             "说明：计划按阶段分 12-18～12-23 推进；实际开发集中在 12-23 完成编码、测试、打包与文档，进度较计划滞后但全部交付项按期完成。",
             fontproperties=fp_reg, fontsize=8.2, color="#64748B")
    fig.tight_layout(rect=(0, 0.04, 1, 1))
    fig.savefig(OUT / "gantt.png", facecolor="white")
    plt.close(fig)


def box(ax, x, y, w, h, fc="#FFFFFF", ec="#94A3B8", lw=1.0, radius=1.2, z=2):
    p = FancyBboxPatch((x, y), w, h, boxstyle=f"round,pad=0,rounding_size={radius}",
                       linewidth=lw, edgecolor=ec, facecolor=fc, zorder=z)
    ax.add_patch(p)
    return p


def text_block(ax, x, y, w, h, title, body, title_color="#0F172A", body_color="#334155",
               title_size=9.6, body_size=8.0, title_fp=fp_bold, body_fp=fp_reg, align_top=True):
    if title:
        ax.text(x + w / 2, y + h - 1.6, title, ha="center", va="top", fontproperties=title_fp,
                fontsize=title_size, color=title_color, zorder=5)
    if body:
        if title and align_top:
            ax.text(x + w / 2, y + h - 5.6, body, ha="center", va="top", fontproperties=body_fp,
                    fontsize=body_size, color=body_color, linespacing=1.42, zorder=5)
        else:
            ax.text(x + w / 2, y + h / 2, body, ha="center", va="center", fontproperties=body_fp,
                    fontsize=body_size, color=body_color, linespacing=1.42, zorder=5)


def arrow(ax, p1, p2, color="#2563EB", lw=1.7, style="-|>", ls="-", rad=0.0, z=6):
    a = FancyArrowPatch(p1, p2, arrowstyle=style, mutation_scale=13, linewidth=lw, color=color,
                        linestyle=ls, connectionstyle=f"arc3,rad={rad}", zorder=z, shrinkA=1, shrinkB=1)
    ax.add_patch(a)


def make_architecture():
    fig = plt.figure(figsize=(13.6, 8.1), dpi=170)
    ax = fig.add_axes([0, 0, 1, 1])
    ax.set_xlim(0, 100)
    ax.set_ylim(0, 100)
    ax.axis("off")
    fig.patch.set_facecolor("white")

    # 标题
    ax.text(1.2, 97.2, "EnvGuard 系统总体架构与数据流", fontproperties=fp_bold, fontsize=14.5, color="#0F172A", va="top")
    ax.text(24.0, 97.0, "（设备模拟器 / 可选 ESP32  ·  Qt 客户端  ·  SQLite  ·  规则引擎与自动策略）",
            fontproperties=fp_reg, fontsize=9, color="#64748B", va="top")

    # ---------------- 设备层 ----------------
    box(ax, 1.2, 10.5, 23.0, 82.5, fc="#F0F7FF", ec="#93C5FD", lw=1.2, radius=1.4)
    ax.text(12.7, 90.6, "设备层（独立进程 EnvSim / 可选 ESP32）", ha="center", va="top",
            fontproperties=fp_bold, fontsize=10, color="#1D4ED8", zorder=5)
    box(ax, 2.6, 64.5, 20.2, 23.0, fc="#FFFFFF", ec="#BFDBFE")
    text_block(ax, 2.6, 64.5, 20.2, 23.0, "环境节点 × 4（客厅 / 主卧 / 书房 / 厨房）",
               "物理模型：温度 · 湿度 · 光照 · CO2\n执行器：风扇 0–3 档 · 灯光 0–100% · 加湿器\n"
               "收到 command：校验参数 → 延迟 70–110ms\n执行 → 回复 ack（含执行器状态快照）\n"
               "内置场景：高温 / 昏暗干燥 / 厨房烹饪 CO2 升高", body_size=7.7)
    box(ax, 2.6, 44.5, 20.2, 17.0, fc="#FFFFFF", ec="#BFDBFE")
    text_block(ax, 2.6, 44.5, 20.2, 17.0, "通信行为",
               "TCP 连接 127.0.0.1:9527\n断线 1.5 秒自动重连、重连后序号归零\n"
               "telemetry 周期 1.2s · heartbeat 周期 3s", body_size=7.8)
    box(ax, 2.6, 13.0, 20.2, 28.0, fc="#FFFFFF", ec="#BFDBFE")
    text_block(ax, 2.6, 13.0, 20.2, 28.0, "设备侧协议处理",
               "hello 注册（device_id / room / model / fw）\ntelemetry 遥测上报（seq 单调递增）\n"
               "heartbeat 心跳\ncommand 执行（参数非法返回 INVALID_PARAM）\nack 应答（ref_seq 对应命令 seq）\n"
               "error 上报（可选）", body_size=7.8)

    # ---------------- 通信链路 ----------------
    arrow(ax, (24.6, 76), (28.8, 76), color="#2563EB", lw=2.0)
    arrow(ax, (28.8, 69), (24.6, 69), color="#0D9488", lw=2.0)
    ax.text(26.7, 78.2, "① 上报", ha="center", fontproperties=fp_bold, fontsize=8.2, color="#1D4ED8")
    ax.text(26.7, 66.6, "⑤ 下发", ha="center", fontproperties=fp_bold, fontsize=8.2, color="#0F766E")
    ax.text(26.7, 55.0, "TCP 9527\nNDJSON\n一行一条\nUTF-8 JSON\n单行 ≤ 64KB", ha="center", va="center",
            fontproperties=fp_reg, fontsize=7.4, color="#475569",
            bbox=dict(boxstyle="round,pad=0.35", fc="#FFFFFF", ec="#CBD5E1", lw=0.8))

    # ---------------- Qt 客户端 ----------------
    box(ax, 29.8, 7.0, 49.4, 86.0, fc="#FFFFFF", ec="#64748B", lw=1.2, radius=1.4)
    ax.text(54.5, 91.2, "Qt 客户端 EnvGuard（Qt 6.11.2 · C++17 · Widgets / Network / Sql / Charts）",
            ha="center", va="top", fontproperties=fp_bold, fontsize=10.2, color="#0F172A", zorder=5)

    # 主线程区域
    box(ax, 31.0, 39.2, 47.0, 48.0, fc="#F5F9FF", ec="#93C5FD", lw=1.0, radius=1.2)
    ax.text(54.5, 85.6, "主线程：界面显示与用户交互（事件循环，异步非阻塞）", ha="center", va="top",
            fontproperties=fp_bold, fontsize=8.8, color="#1D4ED8", zorder=5)
    box(ax, 32.2, 69.5, 44.6, 13.6, fc="#FFFFFF", ec="#93C5FD")
    text_block(ax, 32.2, 69.5, 44.6, 13.6, "DeviceManager（QTcpServer / QTcpSocket）",
               "按行拆包 · JSON 解析与字段校验 · seq 去重 · hello 注册绑定 · 设备在线状态\n"
               "命令下发与 ack 匹配 · 3s 应答超时 · 1s 看门狗（6.5s 离线判定） · 收发日志帧", body_size=7.7)
    box(ax, 32.2, 42.2, 21.4, 24.4, fc="#FFFFFF", ec="#93C5FD")
    text_block(ax, 32.2, 42.2, 21.4, 24.4, "界面页面层（Qt Widgets）",
               "总览看板 · 房间监控\n阈值与策略 · 告警中心\n历史数据 · 通信日志\nQSS 浅色主题 · 布局管理器\n"
               "自绘仪表盘 / 开关 / 房间卡片\n状态徽章代理 · 浮层提示", body_size=7.6)
    box(ax, 55.2, 42.2, 21.6, 24.4, fc="#FFFFFF", ec="#93C5FD")
    text_block(ax, 55.2, 42.2, 21.6, 24.4, "Model/View 与图表",
               "ThresholdModel / AlarmModel\nTelemetryModel / CommandsModel\nCommLogModel\n+ QSortFilterProxyModel 筛选\n"
               "Qt Charts 面积图 / 多房间折线图\nDataCache 曲线缓存", body_size=7.6)

    # 跨线程通道
    arrow(ax, (39.5, 39.0), (39.5, 35.8), color="#7C3AED", lw=1.8)
    arrow(ax, (69.5, 35.8), (69.5, 39.0), color="#7C3AED", lw=1.8)
    ax.text(54.5, 37.4, "Qt::QueuedConnection 队列信号槽（qRegisterMetaType 注册自定义类型）", ha="center", va="center",
            fontproperties=fp_reg, fontsize=7.4, color="#6D28D9",
            bbox=dict(boxstyle="round,pad=0.25", fc="#F5F3FF", ec="#C4B5FD", lw=0.7))

    # 工作线程区域
    box(ax, 31.0, 9.2, 47.0, 26.4, fc="#FFFBEB", ec="#FCD34D", lw=1.0, radius=1.2)
    ax.text(54.5, 33.8, "工作线程 envguard-engine（QThread + Engine，独占 SQLite 连接）", ha="center", va="top",
            fontproperties=fp_bold, fontsize=8.8, color="#B45309", zorder=5)
    box(ax, 32.2, 11.4, 21.2, 19.2, fc="#FFFFFF", ec="#FCD34D")
    text_block(ax, 32.2, 11.4, 21.2, 19.2, "Engine（数据处理层）",
               "ingestTelemetry 遥测入库\nrecordCommandResult 指令记录\n告警增改 / 确认 / 恢复\n"
               "历史与告警查询 · 阈值保存\nCSV 导出（UTF-8 BOM）", body_size=7.6)
    box(ax, 55.2, 11.4, 21.6, 19.2, fc="#FFFFFF", ec="#FCD34D")
    text_block(ax, 55.2, 11.4, 21.6, 19.2, "RuleEngine（纯逻辑，可单测）",
               "告警：阈值判定 + 回差防抖\n严重等级升级 / 降级 / 自动恢复\n自动策略：温度→风扇 2/3 档\n"
               "光照→补光 80%（只开不自动关）\n湿度→加湿器 · 冷却 2 秒", body_size=7.6)

    # ---------------- 数据与输出 ----------------
    arrow(ax, (79.4, 74), (83.0, 74), color="#0F766E", lw=1.6, style="<|-|>")
    ax.text(81.2, 76.2, "读写", ha="center", fontproperties=fp_reg, fontsize=7.2, color="#0F766E")
    box(ax, 83.2, 10.5, 15.6, 82.5, fc="#F8FAFC", ec="#CBD5E1", lw=1.2, radius=1.4)
    ax.text(91.0, 90.6, "数据与输出", ha="center", va="top", fontproperties=fp_bold, fontsize=10, color="#334155", zorder=5)
    box(ax, 84.3, 61.0, 13.4, 25.5, fc="#FFFFFF", ec="#CBD5E1")
    text_block(ax, 84.3, 61.0, 13.4, 25.5, "SQLite（WAL）", "data/envmon.db\n\ndevices 设备\ntelemetry 遥测\nthresholds 阈值\nalarms 告警\ncommands 指令\nsettings 设置",
               body_size=7.4)
    box(ax, 84.3, 36.5, 13.4, 21.5, fc="#FFFFFF", ec="#CBD5E1")
    text_block(ax, 84.3, 36.5, 13.4, 21.5, "运行日志", "logs/envmon.log\n\n文件消息处理器\n时间戳 + 级别\n5MB 轮转\n异常/命令/告警可追溯", body_size=7.4)
    box(ax, 84.3, 12.6, 13.4, 21.0, fc="#FFFFFF", ec="#CBD5E1")
    text_block(ax, 84.3, 12.6, 13.4, 21.0, "CSV 导出", "UTF-8 BOM\n逗号/引号转义\n\n环境采样\n控制记录\n告警记录", body_size=7.4)

    # ---------------- 底部数据流说明 ----------------
    flow = ("数据流：① 设备经 TCP 上报 hello / telemetry / heartbeat / ack  →  ② DeviceManager 拆包、校验、去重并更新在线状态与执行器状态  "
            "→  ③ 遥测经队列信号送入 Engine：入库 + 告警评估 + 自动策略评估\n"
            "                 ④ 策略产生命令建议（commandRequested）→  ⑤ DeviceManager 下发 command 并启动 3s 超时定时器，设备执行后回 ack  →  "
            "⑥ Engine 记录指令结果、界面刷新仪表/曲线/卡片/反馈，告警与历史页可查")
    ax.text(1.2, 5.0, flow, ha="left", va="center", fontproperties=fp_reg, fontsize=7.5, color="#475569", linespacing=1.55)

    fig.savefig(OUT / "architecture.png", facecolor="white")
    plt.close(fig)


def make_git_history():
    out = subprocess.check_output(["git", "log", "--oneline", "--decorate=short", "--date=format:%m-%d %H:%M"], cwd=str(ROOT))
    lines = out.decode("utf-8", errors="replace").splitlines()
    # 取日期列
    out2 = subprocess.check_output(["git", "log", "--pretty=format:%h  %ad  %s", "--date=format:%m-%d %H:%M"], cwd=str(ROOT))
    lines = out2.decode("utf-8", errors="replace").splitlines()
    font_mono = ImageFont.truetype(r"C:\Windows\Fonts\consola.ttf", 22)
    font_cn = ImageFont.truetype(FONT_REG, 21)
    line_h = 36
    width = 1400
    height = 96 + line_h * len(lines) + 26
    img = Image.new("RGB", (width, height), (248, 250, 252))
    d = ImageDraw.Draw(img)
    # 标题栏
    d.rectangle([0, 0, width, 64], fill=(15, 23, 42))
    d.text((26, 18), "git log  —  EnvGuard  (%d commits)" % len(lines), font=ImageFont.truetype(r"C:\Windows\Fonts\consola.ttf", 25),
           fill=(226, 232, 240))
    y = 86
    for i, ln in enumerate(lines):
        h, rest = ln.split("  ", 1)
        date, msg = rest.split("  ", 1)
        d.text((26, y), h, font=font_mono, fill=(37, 99, 235))
        d.text((116, y), date, font=font_mono, fill=(100, 116, 139))
        d.text((286, y), msg, font=font_cn, fill=(15, 23, 42))
        if i < len(lines) - 1:
            d.line([(26, y + 30), (width - 26, y + 30)], fill=(226, 232, 240), width=1)
        y += line_h
    img.save(OUT / "git_history.png")


if __name__ == "__main__":
    make_gantt()
    make_architecture()
    make_git_history()
    print("assets written to", OUT)
