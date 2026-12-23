# -*- coding: utf-8 -*-
"""运行 EnvGuardCapture.exe + EnvSim.exe 完成自动截图取证。
用法：python capture_shots.py --build C:/envguard-build --out docs/screenshots --port 9560
"""
import argparse
import os
import shutil
import subprocess
import sys
import time


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", default=r"C:\envguard-build")
    ap.add_argument("--out", required=True)
    ap.add_argument("--port", default="9560")
    ap.add_argument("--runtime", default=r"C:\envguard-build\capture_run")
    ap.add_argument("--period", default="1200")
    args = ap.parse_args()

    out = os.path.abspath(args.out)
    os.makedirs(out, exist_ok=True)
    rt = args.runtime + "_" + time.strftime("%H%M%S")
    os.makedirs(rt, exist_ok=True)

    env = os.environ.copy()
    env["PATH"] = r"D:\Qt\6.11.2\mingw_64\bin;D:\Qt\Tools\mingw1310_64\bin;" + env.get("PATH", "")
    env["ENVGUARD_SILENT_TOAST"] = "1"  # 取证时关闭浮层提示，避免遮挡界面

    cap_log = open(os.path.join(rt, "capture.log"), "w", encoding="utf-8", errors="replace")
    sim_log = open(os.path.join(rt, "sim.log"), "w", encoding="utf-8", errors="replace")

    cap = subprocess.Popen(
        [
            os.path.join(args.build, "EnvGuardCapture.exe"),
            "--port", args.port,
            "--db", os.path.join(rt, "envmon.db"),
            "--log", os.path.join(rt, "envmon.log"),
            "--out", out,
        ],
        env=env, cwd=rt, stdout=cap_log, stderr=subprocess.STDOUT,
    )
    time.sleep(1.0)
    sim = subprocess.Popen(
        [os.path.join(args.build, "EnvSim.exe"), "--port", args.port, "--period", args.period],
        env=env, cwd=rt, stdout=sim_log, stderr=subprocess.STDOUT,
    )
    rc = None
    try:
        rc = cap.wait(timeout=120)
    except subprocess.TimeoutExpired:
        cap.terminate()
        rc = -1
    time.sleep(0.3)
    sim.terminate()
    try:
        sim.wait(timeout=5)
    except subprocess.TimeoutExpired:
        sim.kill()
    cap_log.close()
    sim_log.close()

    print("capture exit:", rc)
    shots = sorted(f for f in os.listdir(out) if f.endswith(".png"))
    print("screenshots:", len(shots))
    for f in shots:
        print("  ", f, os.path.getsize(os.path.join(out, f)))
    log_path = os.path.join(rt, "capture.log")
    if os.path.exists(log_path):
        lines = open(log_path, encoding="utf-8", errors="replace").read().splitlines()
        print("--- capture.log tail ---")
        for line in lines[-12:]:
            print(line)
    return 0 if rc == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
