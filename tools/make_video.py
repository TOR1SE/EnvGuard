# -*- coding: utf-8 -*-
"""将 record_demo.py 抓取的演示帧合成为带字幕与中文语音解说的 MP4 演示视频。

用法：python tools/make_video.py
输入：C:/envguard-build/video_latest.json 指向的 frames 目录（f_00001.jpg ...）
输出：交付材料/2024414300214-林苗苗-室内环境监测与智能调节-演示视频.mp4
      EnvGuard/docs/video_script.md（解说词与时间轴）
"""
import json
import os
import subprocess
import wave
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

import win32com.client
import pythoncom
import imageio_ffmpeg

ROOT = Path(__file__).resolve().parents[1]
WORK = ROOT.parent
OUT_DIR = WORK / "交付材料"
PREFIX = "2024414300214-林苗苗-室内环境监测与智能调节"
BUILD = Path(r"C:\envguard-build")
FPS = 2.0
TOTAL = 278.5

# (开始秒, 结束秒, 字幕 / 解说词)
CAPTIONS = [
    (0.0, 8.0, "大家好，这是 Qt 应用程序开发课程设计——EnvGuard 室内环境管家：室内环境监测与智能调节系统。"),
    (8.0, 16.0, "系统由 Qt 6 桌面客户端和独立 TCP 设备模拟器 EnvSim 组成，双方通过 JSON 报文通信。"),
    (16.0, 27.0, "总览看板显示在线设备、平均温湿度、未恢复告警，以及自绘仪表、多房间温度对比和房间状态卡片。"),
    (27.0, 36.0, "模拟器启动后，客厅、主卧、书房、厨房四个节点接入；客厅和书房温度超过 28℃，自动策略开启风扇 2 档并逐步降温。"),
    (36.0, 48.0, "进入房间监控页：客厅的实时仪表、近 1 分钟温度曲线和右侧温度对比；红色虚线是 28℃ 上限，风扇正根据回差自动启停。"),
    (48.0, 58.0, "现在关闭客厅的房间自动开关，切换为手动控制：点击风扇 3 档，等待设备应答。"),
    (58.0, 68.0, "绿色反馈显示已执行、往返耗时约 80 毫秒；接着手动开启灯光 70% 和加湿器。"),
    (68.0, 82.0, "重新打开房间自动调节后策略引擎接管执行器；切换到主卧：光照低于 200 lux 自动补光 80%，湿度低时开启加湿器。"),
    (82.0, 102.0, "湿度曲线在 40% 到 45% 的回差带内运行，升到 45% 后自动关闭加湿器并显示应答耗时；这种回差设计避免了执行器频繁启停。"),
    (102.0, 118.0, "这是阈值与策略页：自动调节总开关、三条自动策略与回差说明；下方阈值表支持双击修改、合法性校验并写入 SQLite。"),
    (118.0, 136.0, "关闭自动调节总开关后不再自动下发命令，手动控制解除锁定；重新打开后恢复自动调节。"),
    (136.0, 152.0, "告警中心记录所有越限告警：厨房湿度和二氧化碳、客厅和书房的温度告警，展示级别、回差恢复和确认状态。"),
    (152.0, 160.0, "点击确认选中后，未确认告警变为已确认；环境恢复的告警自动标记为已恢复。"),
    (160.0, 178.0, "历史数据页提供环境采样和控制记录查询，可按房间、时间范围筛选并导出 CSV，页面可见时每 4 秒自动刷新。"),
    (178.0, 190.0, "控制记录中每条指令都有来源、结果、往返耗时和触发原因，全部来自数据库，可以逐条核对。"),
    (190.0, 198.0, "通信日志页实时显示上下行报文，可暂停滚动、按方向或类型筛选。"),
    (198.0, 214.0, "选中下发的命令报文：seq 是 167，指令 set_fan，2 档；对应的应答 ack 用 ref_seq 167 匹配，往返耗时约 110 毫秒。"),
    (214.0, 222.0, "再选中一条遥测报文，下方显示格式化后的原始 JSON，包含四项环境指标和执行器状态。"),
    (222.0, 238.0, "回到总览并切到厨房：湿度 84% 超过上限，仪表数值变红；此前二氧化碳一度升到约 1400 ppm 触发严重告警，各房间仍在自动调节。"),
    (238.0, 248.0, "系统把 SQLite 写入、规则评估和 CSV 导出都放在独立工作线程，界面保持流畅。"),
    (248.0, 260.0, "异常处理：非法报文被拒绝并记录日志，重复序号去重，命令 3 秒未应答记为超时，设备离线时禁用控制，重连后恢复。"),
    (260.0, 276.0, "测试方面：26 项单元测试、6 项集成测试与 39 项端到端断言全部通过，Release 构建零警告。以上就是 EnvGuard 的演示，谢谢观看！"),
]


def synth_tts(text, rate, out_wav):
    pythoncom.CoInitialize()
    v = win32com.client.Dispatch("SAPI.SpVoice")
    voices = v.GetVoices()
    v.Voice = voices.Item(0)  # Microsoft Huihui Desktop - Chinese (Simplified)
    v.Rate = rate
    v.Volume = 100
    stream = win32com.client.Dispatch("SAPI.SpFileStream")
    stream.Format.Type = 22  # SAFT22kHz16BitMono
    stream.Open(out_wav, 3)  # SSFMCreateForWrite
    v.AudioOutputStream = stream
    v.Speak(text)
    stream.Close()


def read_wav(path):
    with wave.open(path, "rb") as w:
        sr = w.getframerate()
        n = w.getnframes()
        data = w.readframes(n)
    return sr, np.frombuffer(data, dtype=np.int16).astype(np.float32) / 32768.0


def build_narration(tts_dir):
    os.makedirs(tts_dir, exist_ok=True)
    sr = 22050
    total = np.zeros(int(sr * (TOTAL + 3)), dtype=np.float32)
    info = []
    for i, (start, end, text) in enumerate(CAPTIONS, 1):
        slot = end - start
        chosen = None
        for rate in (0, 1, 2, 3, 4, 5, 6):
            wav_path = os.path.join(tts_dir, f"c{i:02d}_r{rate}.wav")
            synth_tts(text, rate, wav_path)
            w_sr, data = read_wav(wav_path)
            dur = len(data) / w_sr
            if dur <= slot - 0.35 or rate == 6:
                chosen = (rate, dur, data.copy())
                if w_sr != sr:
                    # 极简重采样（这里 SAPI 固定 22kHz，不会触发）
                    idx = np.linspace(0, len(data) - 1, int(len(data) * sr / w_sr)).astype(int)
                    chosen = (rate, dur, data[idx])
                break
        rate, dur, data = chosen
        offset = int(sr * (start + 0.25))
        end_idx = min(len(total), offset + len(data))
        seg = data[: end_idx - offset]
        # 轻微淡入淡出，防爆音
        fade = int(sr * 0.02)
        if len(seg) > 2 * fade:
            seg[:fade] *= np.linspace(0, 1, fade)
            seg[-fade:] *= np.linspace(1, 0, fade)
        total[offset:end_idx] += seg * 0.92
        info.append((i, start, end, round(dur, 1), rate, text))
        print(f"C{i:02d} [{start:5.1f}-{end:5.1f}] dur={dur:4.1f}s rate={rate} fits={dur <= slot - 0.3}")
    total = np.clip(total, -0.98, 0.98)
    out_wav = os.path.join(tts_dir, "narration.wav")
    with wave.open(out_wav, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(sr)
        w.writeframes((total * 32767).astype(np.int16).tobytes())
    return out_wav, info


def wrap_text(draw, text, font, max_width):
    import re
    tokens = re.findall(r"[A-Za-z0-9_.%/:+\-]+|.", text)
    lines, cur = [], ""
    for tok in tokens:
        if draw.textlength(cur + tok, font=font) <= max_width or not cur:
            cur += tok
        else:
            lines.append(cur)
            cur = tok
    if cur:
        lines.append(cur)
    return lines


def render_frames(frames_dir, proc_dir, fps):
    os.makedirs(proc_dir, exist_ok=True)
    files = sorted(f for f in os.listdir(frames_dir) if f.endswith(".jpg"))
    font = ImageFont.truetype(r"C:\Windows\Fonts\msyhbd.ttc", 41)
    font_badge = ImageFont.truetype(r"C:\Windows\Fonts\msyh.ttc", 27)
    n = len(files)
    for idx, name in enumerate(files):
        t = (idx + 0.5) / fps
        img = Image.open(os.path.join(frames_dir, name)).convert("RGB")
        w, h = img.size
        overlay = Image.new("RGBA", img.size, (0, 0, 0, 0))
        d = ImageDraw.Draw(overlay)
        # 顶部角标
        badge = "EnvGuard 课程设计演示 · 自动语音解说"
        bw = int(d.textlength(badge, font=font_badge)) + 44
        d.rounded_rectangle([34, 28, 34 + bw, 28 + 56], radius=16, fill=(15, 23, 42, 185))
        d.text((34 + 22, 28 + 12), badge, font=font_badge, fill=(255, 255, 255, 235))
        # 底部字幕条
        cap = None
        for s, e, text in CAPTIONS:
            if s <= t < e:
                cap = text
                break
        if cap:
            lines = wrap_text(d, cap, font, w - 200)
            line_h = 56
            bar_h = max(128, 56 + line_h * len(lines) + 34)
            d.rectangle([0, h - bar_h, w, h], fill=(10, 15, 30, 208))
            d.rectangle([0, h - bar_h, w, h - bar_h + 3], fill=(37, 99, 235, 230))
            ty = h - bar_h + (bar_h - line_h * len(lines)) / 2 + 8
            for line in lines:
                tw = d.textlength(line, font=font)
                d.text(((w - tw) / 2, ty), line, font=font, fill=(255, 255, 255, 250))
                ty += line_h
        out = Image.alpha_composite(img.convert("RGBA"), overlay).convert("RGB")
        # 统一缩放到 1440x900 输出，减小体积与编码时间
        out = out.resize((1440, 900), Image.LANCZOS)
        out.save(os.path.join(proc_dir, name), quality=90)
        if (idx + 1) % 60 == 0:
            print(f"  rendered {idx + 1}/{n}")
    return len(files)


def main():
    meta = json.loads((BUILD / "video_latest.json").read_text(encoding="utf-8"))
    frames_dir = meta["frames_dir"]
    run_dir = Path(meta["run_dir"])
    print("frames:", frames_dir, "count:", meta["frame_count"])
    tts_dir = str(run_dir / "tts")
    narration, info = build_narration(tts_dir)
    proc_dir = str(run_dir / "proc_frames")
    n = render_frames(frames_dir, proc_dir, FPS)
    video_dur = n / FPS
    ffmpeg = imageio_ffmpeg.get_ffmpeg_exe()
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    out_mp4 = OUT_DIR / f"{PREFIX}-演示视频.mp4"
    cmd = [
        ffmpeg, "-y", "-hide_banner", "-loglevel", "error",
        "-framerate", str(FPS), "-start_number", "0", "-i", os.path.join(proc_dir, "f_%05d.jpg"),
        "-i", narration,
        "-t", f"{min(video_dur, TOTAL):.1f}",
        "-r", "24", "-c:v", "libx264", "-preset", "medium", "-crf", "22", "-pix_fmt", "yuv420p",
        "-c:a", "aac", "-b:a", "128k", "-movflags", "+faststart",
        str(out_mp4),
    ]
    print("ffmpeg ...")
    subprocess.run(cmd, check=True)
    print("video:", out_mp4, f"{out_mp4.stat().st_size / 1024 / 1024:.1f} MB", "frames:", n, "dur:", video_dur)

    # 解说词文档
    md = ["# 演示视频解说词与时间轴（自动语音合成）", "",
          f"- 视频文件：`{PREFIX}-演示视频.mp4`",
          "- 画面来源：`EnvGuardCapture.exe --demo` 驱动真实运行的 MainWindow 与 EnvSim，每 0.5 秒抓取界面帧（1440×900，24fps 导出）。",
          "- 语音：Windows SAPI 中文语音（Microsoft Huihui Desktop）按分段时间轴合成；如需本人解说，可按本稿重新配音。", "",
          "| 序号 | 时间段（秒） | 画面内容 | 解说词 | TTS 语速 |", "|------|--------------|----------|--------|----------|"]
    scenes = ["总览看板（运行初期）", "总览看板", "总览看板", "总览看板：自动冷却开始", "房间监控：客厅自动调节", "切换客厅手动控制",
              "手动风扇/灯光/加湿反馈", "恢复自动，切主卧湿度曲线", "主卧加湿器回差循环", "阈值与策略页", "总开关关/开", "告警中心",
              "确认告警", "历史数据：环境采样", "历史数据：控制记录", "通信日志", "选中 command 报文", "选中 telemetry 报文",
              "总览：厨房 CO₂ 严重告警", "总览：主卧", "异常处理说明（总览画面）", "测试与总结"]
    for (i, start, end, dur, rate, text), scene in zip(info, scenes):
        md.append(f"| {i} | {start:.0f}–{end:.0f} | {scene} | {text} | {rate}（约 {dur:.1f}s） |")
    (ROOT / "docs" / "video_script.md").write_text("\n".join(md) + "\n", encoding="utf-8")
    print("script doc written")


if __name__ == "__main__":
    main()
