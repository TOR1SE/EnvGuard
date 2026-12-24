# -*- coding: utf-8 -*-
"""运行 EnvGuardCapture 演示录制模式 + EnvSim，抓取约 4.6 分钟的界面帧序列。
用法：python tools/record_demo.py --build C:/envguard-build --port 9586
输出目录：C:/envguard-build/video_run_<时间>/frames  与运行日志（stdout 中打印路径）
"""
import argparse
import json
import os
import subprocess
import sys
import time


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", default=r"C:\envguard-build")
    ap.add_argument("--port", default="9586")
    ap.add_argument("--fps", default="2")
    args = ap.parse_args()

    stamp = time.strftime("%H%M%S")
    run_dir = rf"C:\envguard-build\video_run_{stamp}"
    frames = os.path.join(run_dir, "frames")
    os.makedirs(frames, exist_ok=True)

    env = os.environ.copy()
    env["PATH"] = r"D:\Qt\6.11.2\mingw_64\bin;D:\Qt\Tools\mingw1310_64\bin;" + env.get("PATH", "")
    env["ENVGUARD_SILENT_TOAST"] = "1"

    cap_log = open(os.path.join(run_dir, "capture.log"), "w", encoding="utf-8", errors="replace")
    sim_log = open(os.path.join(run_dir, "sim.log"), "w", encoding="utf-8", errors="replace")

    t0 = time.time()
    cap = subprocess.Popen(
        [
            os.path.join(args.build, "EnvGuardCapture.exe"),
            "--demo", "--frames", frames, "--fps", args.fps,
            "--port", args.port, "--out", os.path.join(run_dir, "shots"),
            "--db", os.path.join(run_dir, "envmon.db"),
            "--log", os.path.join(run_dir, "envmon.log"),
        ],
        env=env, cwd=run_dir, stdout=cap_log, stderr=subprocess.STDOUT,
    )
    time.sleep(1.2)
    sim = subprocess.Popen(
        [os.path.join(args.build, "EnvSim.exe"), "--port", args.port],
        env=env, cwd=run_dir, stdout=sim_log, stderr=subprocess.STDOUT,
    )
    rc = None
    try:
        rc = cap.wait(timeout=340)
    except subprocess.TimeoutExpired:
        cap.terminate()
        rc = -1
    elapsed = time.time() - t0
    sim.terminate()
    try:
        sim.wait(timeout=5)
    except subprocess.TimeoutExpired:
        sim.kill()
    cap_log.close()
    sim_log.close()
    frames_list = sorted(f for f in os.listdir(frames) if f.endswith(".jpg"))
    info = {"run_dir": run_dir, "frames_dir": frames, "frame_count": len(frames_list),
            "capture_rc": rc, "elapsed": elapsed}
    with open(r"C:\envguard-build\video_latest.json", "w", encoding="utf-8") as f:
        json.dump(info, f, ensure_ascii=False, indent=2)
    print(json.dumps(info, ensure_ascii=False))
    return 0 if rc == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
