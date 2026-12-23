# -*- coding: utf-8 -*-
"""EnvGuard 一键打包脚本：部署 Release 可执行程序并生成课程设计提交材料。

用法：python tools/package_release.py
依赖：C:/envguard-release-build 下已编译 EnvGuard.exe、EnvSim.exe（Release）；
       PATH 包含 Qt 的 windeployqt（脚本会自动补上 D:/Qt/... 常见路径）。
输出到 <工作区>/交付材料/：
  ├─ 可执行程序/                     （EnvGuard.exe、EnvSim.exe、Qt 运行库、运行说明.txt）
  ├─ 2024414300214-林苗苗-室内环境监测与智能调节-可执行程序.zip
  ├─ 2024414300214-林苗苗-室内环境监测与智能调节-源代码.zip
  └─ 2024414300214-林苗苗-室内环境监测与智能调节-提交材料.zip（汇总报告/源码/程序/视频）
"""
import os
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]          # EnvGuard
WORK = ROOT.parent                                  # QT大项目
OUT = WORK / "交付材料"
PREFIX = "2024414300214-林苗苗-室内环境监测与智能调节"
BUILD_DIR = Path(r"C:\envguard-release-build")
STAGE = Path(r"C:\envguard-pkg")
QT_BIN = r"D:\Qt\6.11.2\mingw_64\bin"
MINGW_BIN = r"D:\Qt\Tools\mingw1310_64\bin"

RUN_TXT = """EnvGuard 室内环境管家 —— 室内环境检测与智能调节系统（Release 版）
====================================================================
运行环境：Windows 10 / 11 64 位（无需安装 Qt 或其它运行库）

启动方法：
  1. 双击 EnvGuard.exe 打开客户端（默认监听 TCP 9527，数据保存在本目录 data\\envmon.db，日志在 logs\\envmon.log）；
  2. 双击 EnvSim.exe 启动四房间设备模拟器（客厅/主卧/书房/厨房），约 1~2 秒后客户端显示“设备在线 4 / 4”；
  3. 等待 10~20 秒可看到：客厅/书房温度超限 → 自动开启风扇 2 档并逐步降温 → 回落到回差线以下自动关闭；
     主卧光照不足自动补光 80%、湿度低自动开加湿器；厨房湿度/CO₂（约 40 秒后）触发告警。
  4. 在“房间监控”页可关闭本房间“自动调节”后手动控制风扇/灯光/加湿器，并看到设备应答与往返耗时。

命令行参数：
  EnvGuard.exe --port 9527 --db <数据库路径> --log <日志路径>
  EnvSim.exe   --port 9527 --devices living,bedroom,study,kitchen --period 1200 --no-scenario

说明：
  - 全部数据由 EnvSim 通过 TCP + JSON 报文上报，客户端完成解析、告警、自动策略、入库与展示；
  - 关闭客户端窗口时会自动停止工作线程与监听端口并保存数据库；
  - 若 9527 端口被占用，请同时给两个程序指定相同的新端口，例如：
      EnvGuard.exe --port 9530        EnvSim.exe --port 9530
  - 课程设计演示与报告见“提交材料.zip”中的其余文件。
"""


def run(cmd, cwd=None):
    print("[run]", " ".join(str(c) for c in cmd))
    subprocess.run(cmd, cwd=cwd, check=True)


def zip_dir(zf, src_dir, arc_root, skip_parts=()):
    src_dir = Path(src_dir)
    for p in sorted(src_dir.rglob("*")):
        if p.is_dir():
            continue
        rel = p.relative_to(src_dir)
        if any(part in skip_parts for part in rel.parts):
            continue
        if rel.name.endswith((".pyc", ".pyo")) or "__pycache__" in rel.parts:
            continue
        zf.write(p, str(Path(arc_root) / rel))


def make_exe_package():
    if STAGE.exists():
        shutil.rmtree(STAGE, ignore_errors=True)
    STAGE.mkdir(parents=True, exist_ok=True)
    for exe in ("EnvGuard.exe", "EnvSim.exe"):
        shutil.copy2(BUILD_DIR / exe, STAGE / exe)
    env = os.environ.copy()
    env["PATH"] = f"{QT_BIN};{MINGW_BIN};" + env.get("PATH", "")
    run(["windeployqt", "--release", "--no-translations", "--compiler-runtime", str(STAGE / "EnvGuard.exe")], env=env)
    (STAGE / "运行说明.txt").write_text(RUN_TXT, encoding="utf-8")
    # 清理运行时测试数据（若存在）
    rt = STAGE / "runtime_test"
    if rt.exists():
        shutil.rmtree(rt, ignore_errors=True)
    dest = OUT / "可执行程序"
    if dest.exists():
        shutil.rmtree(dest, ignore_errors=True)
    shutil.copytree(STAGE, dest)
    zip_path = OUT / f"{PREFIX}-可执行程序.zip"
    if zip_path.exists():
        zip_path.unlink()
    with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
        zip_dir(zf, dest, "可执行程序")
    print("exe package:", dest, zip_path, f"{zip_path.stat().st_size/1024/1024:.1f} MB")


def make_source_zip():
    zip_path = OUT / f"{PREFIX}-源代码.zip"
    if zip_path.exists():
        zip_path.unlink()
    skip = {"build", "build-envguard", "release", "out", ".qtc_clangd"}
    with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
        zip_dir(zf, ROOT, "EnvGuard", skip_parts=skip)
    print("source zip:", zip_path, f"{zip_path.stat().st_size/1024/1024:.1f} MB")


def make_final_zip():
    items = [
        OUT / f"{PREFIX}-课程设计报告.docx",
        OUT / f"{PREFIX}-源代码.zip",
        OUT / f"{PREFIX}-可执行程序.zip",
        OUT / f"{PREFIX}-演示视频.mp4",
        OUT / "答辩速查与演示说明.md",
    ]
    zip_path = OUT / f"{PREFIX}-提交材料.zip"
    if zip_path.exists():
        zip_path.unlink()
    with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
        for it in items:
            if it.exists():
                zf.write(it, it.name)
            else:
                print("  [warn] 缺少文件，未加入汇总包:", it.name)
    print("final zip:", zip_path, f"{zip_path.stat().st_size/1024/1024:.1f} MB")


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    make_exe_package()
    make_source_zip()
    make_final_zip()
