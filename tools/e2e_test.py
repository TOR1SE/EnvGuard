# -*- coding: utf-8 -*-
"""EnvGuard 端到端测试脚本（仅使用 Python 标准库）。

用假设备（原始 TCP 客户端）连接真实运行的 EnvGuard.exe，验证：
  T01 设备注册与首条遥测入库、阈值自动初始化
  T02 非法 JSON / 缺少字段 / 字段越界 被拒绝且连接保持可用
  T03 重复序号报文被忽略；未匹配的 ack 被忽略；连接仍可用
  T04 未发送 hello 的连接发送遥测被拒绝
  T05 自动调节闭环：温度超限 -> 自动开风扇 2 档 -> ack -> 告警恢复 -> 温度回落 -> 关闭风扇
  T06 未确认连接先 hello 等（略，见 C++ 集成测试）
  T07 命令应答超时：设备不回应 ack，3 秒后记录 timeout
  T08 连接断开后设备离线；同设备重连序号从 1 重新开始可正常接收
  T09 静默设备心跳超时判定离线（看门狗）
用法：python tools/e2e_test.py --build C:/envguard-build
"""
import argparse
import json
import os
import socket
import sqlite3
import subprocess
import sys
import threading
import time

RESULTS = []


def now_ms():
    return int(time.time() * 1000)


def check(name, cond, detail=""):
    RESULTS.append((name, bool(cond), detail))
    print(("  [PASS] " if cond else "  [FAIL] ") + name + ((" | " + str(detail)) if detail else ""))
    return bool(cond)


def wait_until(fn, timeout=5.0, interval=0.08):
    end = time.time() + timeout
    last_exc = None
    while time.time() < end:
        try:
            r = fn()
            if r:
                return r
        except Exception as e:  # noqa
            last_exc = e
        time.sleep(interval)
    if last_exc:
        print("    wait_until last exception:", last_exc)
    return None


class FakeDevice:
    def __init__(self, port, device_id, room):
        self.device_id = device_id
        self.room = room
        self.seq = 0
        self.inbox = []
        self.lock = threading.Lock()
        self.sock = socket.create_connection(("127.0.0.1", port), timeout=5)
        self.sock.settimeout(0.2)
        self.alive = True
        self.thread = threading.Thread(target=self._reader, daemon=True)
        self.thread.start()

    def _reader(self):
        buf = b""
        while self.alive:
            try:
                data = self.sock.recv(65536)
                if not data:
                    break
                buf += data
                while b"\n" in buf:
                    line, buf = buf.split(b"\n", 1)
                    line = line.strip()
                    if line:
                        try:
                            obj = json.loads(line.decode("utf-8"))
                            with self.lock:
                                self.inbox.append(obj)
                        except Exception as e:  # noqa
                            print("    [warn] bad frame from server:", line[:80], e)
            except socket.timeout:
                continue
            except OSError:
                break

    def send(self, obj):
        self.send_raw((json.dumps(obj, ensure_ascii=False, separators=(",", ":")) + "\n").encode("utf-8"))

    def send_raw(self, data: bytes):
        self.sock.sendall(data)

    def clear_inbox(self):
        with self.lock:
            self.inbox.clear()

    def wait_for(self, pred, timeout=4.0):
        end = time.time() + timeout
        while time.time() < end:
            with self.lock:
                for i, m in enumerate(self.inbox):
                    if pred(m):
                        return self.inbox.pop(i)
            time.sleep(0.04)
        return None

    def hello(self):
        self.send({
            "type": "hello", "device_id": self.device_id, "room": self.room,
            "model": "FakeDevice-Test", "fw": "0.9-test",
            "sensors": ["temperature", "humidity", "light", "co2"],
            "actuators": ["fan", "light", "humidifier"], "ts": now_ms(),
        })

    @staticmethod
    def state(fan=0, light_on=False, brightness=0, hum=False):
        return {
            "fan": {"on": fan > 0, "level": fan},
            "light": {"on": light_on, "brightness": brightness if light_on else 0},
            "humidifier": {"on": hum},
        }

    def telemetry(self, temp=25.0, hum=55.0, light=400.0, co2=600.0, actuators=None, seq=None):
        if seq is None:
            self.seq += 1
            seq = self.seq
        self.send({
            "type": "telemetry", "device_id": self.device_id, "seq": seq, "ts": now_ms(),
            "data": {"temperature": temp, "humidity": hum, "light": light, "co2": co2},
            "actuators": actuators or self.state(),
        })
        return seq

    def ack_ok(self, cmd_msg, actuators=None, message="执行成功"):
        self.seq += 1
        self.send({
            "type": "ack", "device_id": self.device_id, "seq": self.seq,
            "ref_seq": cmd_msg["seq"], "cmd": cmd_msg["cmd"], "status": "ok",
            "code": "", "message": message, "ts": now_ms(),
            "state": actuators or self.state(),
        })

    def close(self):
        self.alive = False
        try:
            self.sock.close()
        except Exception:  # noqa
            pass


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", default=r"C:\envguard-build")
    ap.add_argument("--port", default="9572")
    ap.add_argument("--runtime", default=r"C:\envguard-build\e2e_run")
    args = ap.parse_args()

    rt = args.runtime + "_" + time.strftime("%H%M%S")
    os.makedirs(rt, exist_ok=True)
    db = os.path.join(rt, "e2e.db")
    log = os.path.join(rt, "e2e.log")
    port = int(args.port)

    env = os.environ.copy()
    env["PATH"] = r"D:\Qt\6.11.2\mingw_64\bin;D:\Qt\Tools\mingw1310_64\bin;" + env.get("PATH", "")

    app_out = open(os.path.join(rt, "app_stdout.txt"), "w", encoding="utf-8", errors="replace")
    app = subprocess.Popen(
        [os.path.join(args.build, "EnvGuard.exe"), "--port", str(port), "--db", db, "--log", log],
        env=env, cwd=rt, stdout=app_out, stderr=subprocess.STDOUT,
    )

    def log_text():
        try:
            return open(log, encoding="utf-8", errors="replace").read()
        except Exception:  # noqa
            return ""

    def q(sql, params=()):
        con = sqlite3.connect(db, timeout=4)
        con.row_factory = sqlite3.Row
        try:
            return con.execute(sql, params).fetchall()
        finally:
            con.close()

    def wait_log(substr, timeout=6.0):
        return wait_until(lambda: substr in log_text(), timeout=timeout)

    # 等待端口与数据库就绪
    def port_open():
        try:
            s = socket.create_connection(("127.0.0.1", port), timeout=0.3)
            s.close()
            return True
        except OSError:
            return False

    if not wait_until(port_open, timeout=10):
        print("FAIL: 端口未监听，应用可能启动失败")
        print(log_text()[-2000:])
        app.terminate()
        return 1
    if not wait_until(lambda: "数据库] 已就绪" in log_text(), timeout=8):
        print("FAIL: 数据库未就绪")
        print(log_text()[-2000:])
        app.terminate()
        return 1
    print("[setup] 应用已启动，端口", port, "数据库", db)

    devs = []
    try:
        # ---------------- T01 ----------------
        print("\n=== T01 设备注册与首条遥测 ===")
        dev_a = FakeDevice(port, "env-t01", "测试A")
        devs.append(dev_a)
        dev_a.hello()
        ok = wait_log("设备上线：测试A（设备注册上线）", 3)
        check("T01.1 hello 注册后日志出现设备上线", ok)
        dev_a.clear_inbox()
        dev_a.telemetry(temp=25.0, hum=55.0, light=400.0, co2=600.0)
        row = wait_until(lambda: q("select * from telemetry where device_id='env-t01'"), 3)
        check("T01.2 遥测写入 telemetry 表", row and len(row) == 1, f"rows={len(row) if row else 0}")
        if row:
            r = row[0]
            check("T01.3 字段解析正确（温度/湿度/光照/CO2/房间）",
                  abs(r["temperature"] - 25.0) < 0.01 and abs(r["humidity"] - 55.0) < 0.01
                  and abs(r["light"] - 400.0) < 0.01 and abs(r["co2"] - 600.0) < 0.01 and r["room"] == "测试A",
                  f"T={r['temperature']} H={r['humidity']} L={r['light']} C={r['co2']} room={r['room']}")
        th = q("select * from thresholds where room='测试A'")
        check("T01.4 新房间自动初始化默认阈值", len(th) == 1 and th[0]["temp_high"] == 28.0 and th[0]["auto_enabled"] == 1,
              dict(th[0]) if th else "none")
        al = q("select * from alarms where room='测试A'")
        check("T01.5 舒适数据不产生告警", len(al) == 0, f"alarms={len(al)}")
        cmds = q("select * from commands where room='测试A'")
        check("T01.6 舒适数据不触发自动命令", len(cmds) == 0, f"cmds={len(cmds)}")
        drow = q("select * from devices where device_id='env-t01'")
        check("T01.7 devices 表记录设备与房间", len(drow) == 1 and drow[0]["room"] == "测试A")
        time.sleep(0.3)

        # ---------------- T02 ----------------
        print("\n=== T02 异常报文处理 ===")
        base_count = len(q("select * from telemetry where room='测试A'"))
        dev_a.clear_inbox()
        dev_a.send_raw(b"{this is not json\n")
        e1 = dev_a.wait_for(lambda m: m.get("type") == "error", 2.5)
        check("T02.1 非法 JSON 返回 error 报文", e1 is not None and e1.get("code") == "BAD_MESSAGE", e1)
        check("T02.1b 日志记录解析失败", "报文解析失败" in log_text())

        dev_a.clear_inbox()
        dev_a.send({"type": "telemetry", "device_id": "env-t01", "seq": 900, "ts": now_ms(),
                    "data": {"temperature": 25.0, "light": 400.0, "co2": 600.0}, "actuators": {}})
        e2 = dev_a.wait_for(lambda m: m.get("type") == "error", 2.5)
        check("T02.2 缺少 humidity 字段被拒绝", e2 is not None and "humidity" in (e2 or {}).get("message", ""), e2)

        dev_a.clear_inbox()
        dev_a.send({"type": "telemetry", "device_id": "env-t01", "seq": 901, "ts": now_ms(),
                    "data": {"temperature": 25.0, "humidity": 150.0, "light": 400.0, "co2": 600.0}, "actuators": {}})
        e3 = dev_a.wait_for(lambda m: m.get("type") == "error", 2.5)
        check("T02.3 湿度=150 越界被拒绝", e3 is not None and "humidity" in (e3 or {}).get("message", ""), e3)

        check("T02.4 异常报文均未入库", len(q("select * from telemetry where room='测试A'")) == base_count)

        dev_a.telemetry(temp=25.5, hum=56.0, light=420.0, co2=610.0)  # seq 2
        rows = wait_until(lambda: len(q("select * from telemetry where room='测试A'")) == base_count + 1 and
                          q("select * from telemetry where room='测试A' order by id desc limit 1"), 3)
        check("T02.5 异常后连接仍可正常上报", bool(rows) and abs(rows[0]["temperature"] - 25.5) < 0.01)
        time.sleep(0.3)

        # ---------------- T03 ----------------
        print("\n=== T03 重复报文与未匹配应答 ===")
        cnt_before = len(q("select * from telemetry where room='测试A'"))
        dup = dev_a.telemetry(temp=25.8, hum=56.0, light=420.0, co2=610.0, seq=2)  # 字段合法但重复 seq=2
        time.sleep(0.8)
        cnt_after = len(q("select * from telemetry where room='测试A'"))
        check("T03.1 重复序号遥测被忽略（不写入且不触发告警）", cnt_before == cnt_after, f"{cnt_before}->{cnt_after}")
        check("T03.1b 日志记录重复报文", "重复遥测 seq=2" in log_text())
        check("T03.1c 重复报文未产生温度告警", len(q("select * from alarms where room='测试A' and metric='temperature'")) == 0)

        dev_a.clear_inbox()
        dev_a.seq += 1
        dev_a.send({"type": "ack", "device_id": "env-t01", "seq": dev_a.seq, "ref_seq": 99999, "cmd": "set_fan",
                    "status": "ok", "code": "", "message": "x", "ts": now_ms(), "state": dev_a.state()})
        time.sleep(0.5)
        check("T03.2 未匹配的 ack 被忽略且不崩溃", "无法匹配的应答 ref_seq=99999" in log_text())
        dev_a.telemetry(temp=25.2, hum=55.0, light=410.0, co2=605.0)  # seq 3
        ok = wait_until(lambda: len(q("select * from telemetry where room='测试A'")) == cnt_after + 1, 3)
        check("T03.3 未匹配 ack 之后连接仍可用", bool(ok))
        time.sleep(0.3)

        # ---------------- T04 ----------------
        print("\n=== T04 未注册连接被拒绝 ===")
        s_unreg = socket.create_connection(("127.0.0.1", port), timeout=3)
        s_unreg.settimeout(3)
        msg = {"type": "telemetry", "device_id": "env-unreg", "seq": 1, "ts": now_ms(),
               "data": {"temperature": 25, "humidity": 50, "light": 300, "co2": 600}}
        s_unreg.sendall((json.dumps(msg) + "\n").encode("utf-8"))
        resp = b""
        try:
            resp = s_unreg.recv(4096)
        except socket.timeout:
            pass
        s_unreg.close()
        err = {}
        try:
            err = json.loads(resp.decode("utf-8").strip().splitlines()[0])
        except Exception:  # noqa
            pass
        check("T04.1 未 hello 的遥测被拒绝并返回 error", err.get("type") == "error" and "未注册" in err.get("message", ""), err)
        check("T04.2 未注册设备数据未入库", len(q("select * from telemetry where device_id='env-unreg'")) == 0)

        # ---------------- T05 ----------------
        print("\n=== T05 自动调节闭环（温度→风扇） ===")
        dev_a.clear_inbox()
        t0 = time.time()
        dev_a.telemetry(temp=29.5, hum=55.0, light=400.0, co2=600.0, actuators=dev_a.state(fan=0))  # seq 4
        cmd1 = dev_a.wait_for(lambda m: m.get("type") == "command" and m.get("cmd") == "set_fan", 3.5)
        check("T05.1 温度 29.5℃ 触发自动命令 set_fan", cmd1 is not None, cmd1)
        if cmd1:
            check("T05.2 自动命令参数为 2 档且目标设备正确",
                  cmd1.get("params", {}).get("level") == 2 and cmd1.get("device_id") == "env-t01", cmd1.get("params"))
        # 告警应已产生
        al = wait_until(lambda: q("select * from alarms where room='测试A' and metric='temperature' and status='active'"), 2)
        check("T05.3 温度超限产生未恢复告警", bool(al), dict(al[0]) if al else None)

        if cmd1:
            dev_a.ack_ok(cmd1, actuators=dev_a.state(fan=2), message="风扇已设为 2 档")
            crow = wait_until(lambda: q("select * from commands where room='测试A' and cmd='set_fan' and status='ok'"), 3)
            if crow:
                c = crow[0]
                check("T05.4 ack 后指令记录为成功并写入耗时/来源",
                      c["source"] == "auto" and c["latency_ms"] >= 0 and c["source"] == "auto" and "2 档" in c["message"]
                      and c["reason"] and "温度" in c["reason"],
                      f"status={c['status']} latency={c['latency_ms']} reason={c['reason']}")
            else:
                check("T05.4 ack 后指令记录为成功并写入耗时/来源", False, "no command row")

        time.sleep(max(0.0, 0.9 - (time.time() - t0)))
        dev_a.clear_inbox()
        dev_a.telemetry(temp=27.4, hum=55.0, light=400.0, co2=600.0, actuators=dev_a.state(fan=2))  # seq 5
        resolved = wait_until(lambda: q("select * from alarms where room='测试A' and metric='temperature' and status='resolved'"), 2.5)
        check("T05.5 温度回落到 27.4℃（回差线内）告警自动恢复", bool(resolved))
        unexpected = dev_a.wait_for(lambda m: m.get("type") == "command", 0.8)
        check("T05.6 回差带内不重复下发命令", unexpected is None, unexpected)

        # 等到冷却结束，温度继续回落到 27.1℃ 应自动关风扇
        time.sleep(max(0.0, 2.4 - (time.time() - t0)))
        dev_a.clear_inbox()
        dev_a.telemetry(temp=27.1, hum=55.0, light=400.0, co2=600.0, actuators=dev_a.state(fan=2))  # seq 6
        cmd2 = dev_a.wait_for(lambda m: m.get("type") == "command" and m.get("cmd") == "set_fan", 3.0)
        check("T05.7 温度 27.1℃ 触发自动关闭风扇", cmd2 is not None and cmd2.get("params", {}).get("level") == 0, cmd2)
        if cmd2:
            dev_a.ack_ok(cmd2, actuators=dev_a.state(fan=0), message="风扇已关闭")
            crow = wait_until(lambda: q("select * from commands where room='测试A' and status='ok' and params like '%\"level\":0%'"), 3)
            check("T05.8 关闭风扇指令执行成功并入库", bool(crow), q("select cmd,params,status from commands where room='测试A' order by id desc limit 1"))
        time.sleep(0.3)

        # ---------------- T07 ----------------
        print("\n=== T07 命令应答超时 ===")
        dev_b = FakeDevice(port, "env-t02", "测试B")
        devs.append(dev_b)
        dev_b.hello()
        wait_until(lambda: "设备上线：测试B" in log_text(), 3)
        dev_b.telemetry(temp=29.6, hum=55.0, light=400.0, co2=600.0, actuators=dev_b.state(fan=0))
        cmd_b = dev_b.wait_for(lambda m: m.get("type") == "command" and m.get("cmd") == "set_fan", 3.5)
        check("T07.1 测试B 收到自动命令（不回复 ack）", cmd_b is not None, cmd_b)
        t_sent = time.time()
        trow = wait_until(lambda: q("select * from commands where room='测试B' and status='timeout'"), 5.0)
        waited = time.time() - t_sent
        check("T07.2 约 3 秒后记录为应答超时", bool(trow) and 2.6 <= waited <= 4.5, f"waited={waited:.2f}s")
        if trow:
            c = trow[0]
            check("T07.3 超时记录字段完整（source=auto, latency=-1, 消息含 3000ms）",
                  c["source"] == "auto" and c["latency_ms"] == -1 and "3000" in c["message"], dict(c))
        time.sleep(0.5)

        # ---------------- T08 ----------------
        print("\n=== T08 断线离线与重连（序号重置） ===")
        dev_c = FakeDevice(port, "env-t03", "测试C")
        devs.append(dev_c)
        dev_c.hello()
        dev_c.telemetry(temp=25.0, hum=55.0, light=400.0, co2=600.0)
        ok = wait_until(lambda: q("select * from telemetry where room='测试C'"), 3)
        check("T08.1 测试C 正常上报", bool(ok))
        dev_c.close()
        ok = wait_until(lambda: "设备离线：测试C（连接断开）" in log_text(), 4)
        check("T08.2 连接断开后判定离线并写日志", bool(ok))
        dev_c2 = FakeDevice(port, "env-t03", "测试C")
        devs.append(dev_c2)
        dev_c2.hello()
        check("T08.3 同一设备重连后重新注册上线", bool(wait_until(lambda: "设备上线：测试C（设备注册上线）" in log_text(), 3)))
        check("T08.3b 重连日志包含新会话", "设备已上线：测试C" in log_text())
        dev_c2.telemetry(temp=26.0, hum=56.0, light=410.0, co2=610.0)  # 新连接 seq 从 1 开始
        rows = wait_until(lambda: len(q("select * from telemetry where room='测试C'")) == 2, 3)
        check("T08.4 重连后序号从 1 重新开始仍被接收（去重状态已重置）", bool(rows),
              f"rows={len(q('select * from telemetry where room=\'测试C\''))}")

        # ---------------- T09 ----------------
        print("\n=== T09 静默设备心跳超时（看门狗） ===")
        dev_d = FakeDevice(port, "env-t04", "测试D")
        devs.append(dev_d)
        dev_d.hello()
        dev_d.telemetry(temp=25.0, hum=55.0, light=400.0, co2=600.0)
        check("T09.1 测试D 上报成功", bool(wait_until(lambda: q("select * from telemetry where room='测试D'"), 3)))
        t_quiet = time.time()
        ok = wait_until(lambda: "设备离线：测试D（心跳超时）" in log_text(), 10.0, 0.2)
        waited = time.time() - t_quiet
        check("T09.2 约 6.5~8.5 秒无报文后判定心跳超时离线", bool(ok) and 5.5 <= waited <= 9.5, f"waited={waited:.2f}s")
        dev_d.telemetry(temp=25.5, hum=55.0, light=400.0, co2=600.0)  # 同一连接恢复上报
        check("T09.3 恢复上报后重新上线", bool(wait_until(lambda: "恢复在线" in log_text() or "设备上线：测试D" in log_text(), 3)))
        time.sleep(0.5)

        # 汇总
        failed = [r for r in RESULTS if not r[1]]
        print("\n================ 汇总 ================")
        print(f"通过 {len(RESULTS) - len(failed)} / {len(RESULTS)}")
        if failed:
            for name, _, detail in failed:
                print("  FAILED:", name, "|", detail)
        print("运行目录:", rt)
        return 0 if not failed else 1
    finally:
        for d in devs:
            d.close()
        try:
            app.terminate()
            app.wait(timeout=5)
        except Exception:  # noqa
            app.kill()
        app_out.close()


if __name__ == "__main__":
    sys.exit(main())
