#!/usr/bin/env python3
"""Chinese source-to-OTA helper for ESP32 OLED Hub."""

from __future__ import annotations

import argparse
import http.server
import json
import os
import queue
import shutil
import subprocess
import tempfile
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
import zipfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
DEFAULT_SKETCH = ROOT / "ESP32OLEDHub"
FQBN = "esp32:esp32:esp32s3:FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,PSRAM=opi,USBMode=default,CDCOnBoot=default"
MAX_UPLOAD = 80 * 1024 * 1024
ARDUINO_CLI_URL = "https://downloads.arduino.cc/arduino-cli/arduino-cli_latest_Windows_64bit.zip"


state_lock = threading.Lock()
subscribers: list[queue.Queue[str]] = []
state = {
    "busy": False,
    "phase": "空闲",
    "last_bin": "",
    "last_error": "",
    "updated_at": time.time(),
}


HTML = r"""<!doctype html>
<html lang="zh-CN">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width,initial-scale=1">
  <title>OLED Hub 源码烧录助手</title>
  <style>
    :root{--ink:#11130f;--paper:#eee8d8;--card:#fff9e8;--acid:#caff35;--bad:#ff684d;--muted:#6c7065}
    *{box-sizing:border-box}
    body{margin:0;min-height:100vh;background:var(--paper);color:var(--ink);font-family:"Microsoft YaHei","Segoe UI",sans-serif}
    main{max-width:980px;margin:auto;padding:20px 16px 36px}
    header{display:flex;justify-content:space-between;gap:12px;align-items:flex-start;border-bottom:4px solid var(--ink);padding-bottom:14px}
    h1{margin:0;font-size:clamp(34px,8vw,72px);line-height:.9;letter-spacing:-.04em}
    .tag{border:2px solid var(--ink);background:var(--acid);padding:8px 10px;font:900 12px ui-monospace,monospace;box-shadow:3px 3px 0 var(--ink)}
    .grid{display:grid;grid-template-columns:1.1fr .9fr;gap:14px;margin-top:18px}
    section{border:2px solid var(--ink);background:var(--card);box-shadow:4px 4px 0 var(--ink);padding:14px}
    h2{margin:0 0 10px;font-size:22px}
    label{display:block;margin:10px 0;color:var(--muted);font-weight:800;font-size:12px}
    input{width:100%;margin-top:5px;border:0;border-bottom:2px solid var(--ink);background:transparent;padding:8px 2px;font:700 15px ui-monospace,monospace;outline:0}
    input[type=file]{font-family:inherit}
    button{width:100%;min-height:44px;margin-top:9px;border:2px solid var(--ink);background:var(--ink);color:var(--acid);font-weight:950;letter-spacing:.06em;cursor:pointer;box-shadow:3px 3px 0 #6b6f63}
    button.secondary{background:transparent;color:var(--ink);box-shadow:3px 3px 0 var(--ink)}
    button:disabled{opacity:.45;cursor:not-allowed}
    .row{display:grid;grid-template-columns:1fr 1fr;gap:10px}
    .oled{background:#020302;border:2px solid #4d5149;padding:10px;margin-bottom:10px}
    canvas{display:block;width:100%;image-rendering:pixelated;background:#020302}
    pre{height:360px;overflow:auto;margin:0;background:#080906;color:#d8ff9d;padding:12px;font:12px/1.45 ui-monospace,monospace;border:2px solid var(--ink);white-space:pre-wrap}
    .status{display:grid;grid-template-columns:repeat(3,1fr);gap:10px;margin-top:10px}
    .pill{border:2px solid var(--ink);padding:10px;background:#f6efd9}
    .pill span{display:block;color:var(--muted);font-size:11px;font-weight:800}
    .pill strong{display:block;margin-top:5px;font:900 15px ui-monospace,monospace}
    .note{color:var(--muted);font-size:12px;line-height:1.6}
    @media(max-width:760px){.grid,.row,.status{grid-template-columns:1fr}header{display:block}.tag{display:inline-block;margin-top:10px}}
  </style>
</head>
<body>
  <main>
    <header>
      <div><h1>源码烧录<br>助手</h1><p class="note">电脑负责编译，ESP32 负责 OTA 接收，手机可以打开这个页面远程触发。</p></div>
      <div class="tag">ESP32-S3 N16R8 / OLED HUB</div>
    </header>
    <div class="grid">
      <section>
        <h2>烧录目标</h2>
        <label>设备地址<input id="device" value="http://192.168.4.1"></label>
        <label>arduino-cli 路径（留空自动查找或下载便携版）<input id="cli" placeholder="C:\path\to\arduino-cli.exe"></label>
        <div class="row">
          <button id="buildCurrent">编译当前仓库并无线烧录</button>
          <button id="status" class="secondary">读取设备 OTA 状态</button>
        </div>
        <label>上传源码 ZIP 后编译烧录<input id="zipFile" type="file" accept=".zip,application/zip"></label>
        <button id="buildZip">上传源码 ZIP 并烧录</button>
        <label>上传现成 .bin 后直接烧录<input id="binFile" type="file" accept=".bin,application/octet-stream"></label>
        <button id="flashBin">直接烧录 .bin</button>
        <p class="note">源码 ZIP 需要包含 Arduino sketch，也就是至少一个 `.ino` 文件。助手会阻止路径穿越 ZIP，并且不会执行源码包里的脚本。</p>
      </section>
      <section>
        <h2>实时预览</h2>
        <div class="oled"><canvas id="oled" width="128" height="64"></canvas></div>
        <div class="status">
          <div class="pill"><span>阶段</span><strong id="phase">空闲</strong></div>
          <div class="pill"><span>产物</span><strong id="artifact">无</strong></div>
          <div class="pill"><span>设备</span><strong id="deviceState">未读取</strong></div>
        </div>
      </section>
    </div>
    <section style="margin-top:14px">
      <h2>实时日志</h2>
      <pre id="log"></pre>
    </section>
  </main>
  <script>
    const $=id=>document.getElementById(id), logEl=$('log');
    function draw(lines,bad=false){const c=$('oled'),x=c.getContext('2d');x.imageSmoothingEnabled=false;x.fillStyle='#020302';x.fillRect(0,0,128,64);x.fillStyle=bad?'#ffb29d':'#eaffb4';x.font='9px monospace';lines.slice(0,5).forEach((line,i)=>x.fillText(line.slice(0,20),4,12+i*11))}
    function addLog(line){logEl.textContent+=line+'\n';logEl.scrollTop=logEl.scrollHeight;if(line.includes('[错误]'))draw(['BUILD FAILED','CHECK LOG'],true);else if(line.includes('[完成]'))draw(['FLASH DONE','REBOOT ESP32']);else if(line.includes('[烧录]'))draw(['OTA FLASHING','KEEP POWER']);else if(line.includes('[编译]'))draw(['COMPILING','SOURCE CODE'])}
    function qs(){return '?device='+encodeURIComponent($('device').value.trim())+'&cli='+encodeURIComponent($('cli').value.trim())}
    async function post(url,body,type){const r=await fetch(url+qs(),{method:'POST',body,headers:type?{'Content-Type':type}:{}});const data=await r.json().catch(()=>({ok:false,error:'返回不是 JSON'}));if(!r.ok||!data.ok)throw new Error(data.error||'操作失败');return data}
    async function runButton(btn,fn){btn.disabled=true;try{await fn()}catch(e){addLog('[错误] '+e.message)}finally{btn.disabled=false}}
    $('buildCurrent').onclick=()=>runButton($('buildCurrent'),()=>post('/api/build-current',new Uint8Array(),'application/octet-stream'));
    $('buildZip').onclick=()=>runButton($('buildZip'),async()=>{const f=$('zipFile').files[0];if(!f)throw new Error('请先选择源码 ZIP');await post('/api/build-zip',await f.arrayBuffer(),'application/zip')});
    $('flashBin').onclick=()=>runButton($('flashBin'),async()=>{const f=$('binFile').files[0];if(!f)throw new Error('请先选择 .bin 固件');await post('/api/flash-bin',await f.arrayBuffer(),'application/octet-stream')});
    $('status').onclick=()=>runButton($('status'),async()=>{const r=await fetch('/api/device-status'+qs());const data=await r.json();$('deviceState').textContent=data.state||data.error||'未知';draw(['DEVICE '+($('deviceState').textContent).slice(0,12),'FREE '+(data.free_sketch||'--')])});
    new EventSource('/api/events').onmessage=e=>{const msg=JSON.parse(e.data);$('phase').textContent=msg.phase||'运行中';if(msg.artifact)$('artifact').textContent=msg.artifact.split(/[\\/]/).pop();addLog(msg.line)};
    draw(['READY','SOURCE OTA','192.168.4.1']);
  </script>
</body>
</html>
"""


def update_state(**changes: str) -> None:
    with state_lock:
        state.update(changes)
        state["updated_at"] = time.time()


def emit(line: str, phase: str | None = None, artifact: str | None = None) -> None:
    if phase:
        update_state(phase=phase)
    if artifact:
        update_state(last_bin=artifact)
    payload = json.dumps({"line": line, "phase": state["phase"], "artifact": state["last_bin"]}, ensure_ascii=False)
    with state_lock:
        dead: list[queue.Queue[str]] = []
        for subscriber in subscribers:
            try:
                subscriber.put_nowait(payload)
            except queue.Full:
                dead.append(subscriber)
        for subscriber in dead:
            subscribers.remove(subscriber)


def json_response(handler: http.server.BaseHTTPRequestHandler, status: int, body: dict) -> None:
    data = json.dumps(body, ensure_ascii=False).encode("utf-8")
    handler.send_response(status)
    handler.send_header("Content-Type", "application/json; charset=utf-8")
    handler.send_header("Cache-Control", "no-store")
    handler.send_header("Content-Length", str(len(data)))
    handler.end_headers()
    handler.wfile.write(data)


def read_body(handler: http.server.BaseHTTPRequestHandler) -> bytes:
    size = int(handler.headers.get("Content-Length", "0") or "0")
    if size <= 0:
        return b""
    if size > MAX_UPLOAD:
        raise ValueError("上传文件太大")
    return handler.rfile.read(size)


def find_arduino_cli(override: str) -> Path:
    if override:
        candidate = Path(override).expanduser()
        if candidate.exists():
            return candidate
        raise FileNotFoundError(f"找不到 arduino-cli: {candidate}")
    found = shutil.which("arduino-cli")
    if found:
        return Path(found)
    cached = ROOT / ".tool-cache" / "arduino-cli" / "arduino-cli.exe"
    if cached.exists():
        return cached
    emit("[准备] 未找到 arduino-cli，下载官方便携版", "准备工具链")
    cached.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        zip_path = Path(tmp) / "arduino-cli.zip"
        urllib.request.urlretrieve(ARDUINO_CLI_URL, zip_path)
        with zipfile.ZipFile(zip_path) as archive:
            archive.extractall(cached.parent)
    if not cached.exists():
        extracted = next(cached.parent.rglob("arduino-cli.exe"), None)
        if extracted:
            shutil.move(str(extracted), cached)
    if not cached.exists():
        raise FileNotFoundError("arduino-cli 下载失败")
    return cached


def safe_extract_zip(data: bytes) -> Path:
    work = Path(tempfile.mkdtemp(prefix="oledhub-src-"))
    zip_path = work / "source.zip"
    zip_path.write_bytes(data)
    with zipfile.ZipFile(zip_path) as archive:
        infos = archive.infolist()
        if len(infos) > 600:
            raise ValueError("ZIP 文件数量过多")
        root = (work / "src").resolve()
        for info in infos:
            target = (root / info.filename).resolve()
            try:
                target.relative_to(root)
            except ValueError as exc:
                raise ValueError("ZIP 路径不安全")
            if info.is_dir():
                continue
            if info.file_size > MAX_UPLOAD:
                raise ValueError("ZIP 内部文件过大")
        archive.extractall(root)
    return root


def find_sketch(root: Path) -> Path:
    ino_files = sorted(root.rglob("*.ino"))
    if not ino_files:
        raise FileNotFoundError("源码中没有找到 .ino 文件")
    preferred = [path for path in ino_files if path.parent.name == "ESP32OLEDHub"]
    return (preferred[0] if preferred else ino_files[0]).parent


def run_command(args: list[str], cwd: Path) -> None:
    emit("[命令] " + " ".join(f'"{arg}"' if " " in arg else arg for arg in args))
    process = subprocess.Popen(
        args,
        cwd=str(cwd),
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        encoding="utf-8",
        errors="replace",
    )
    assert process.stdout is not None
    for line in process.stdout:
        emit(line.rstrip())
    code = process.wait()
    if code:
        raise RuntimeError(f"命令失败，退出码 {code}")


def newest_ota_bin(sketch: Path) -> Path:
    bins = [path for path in sketch.rglob("*.ino.bin") if "merged" not in path.name.lower()]
    if not bins:
        raise FileNotFoundError("没有找到可 OTA 的 .ino.bin 产物")
    return max(bins, key=lambda path: path.stat().st_mtime)


def compile_sketch(sketch: Path, cli: Path) -> Path:
    emit(f"[编译] sketch: {sketch}", "编译源码")
    run_command([str(cli), "compile", "--export-binaries", "--fqbn", FQBN, str(sketch)], ROOT)
    bin_path = newest_ota_bin(sketch)
    emit(f"[编译] 固件产物: {bin_path}", "编译完成", str(bin_path))
    return bin_path


def normalize_device(device: str) -> str:
    value = (device or "http://192.168.4.1").strip().rstrip("/")
    parsed = urllib.parse.urlparse(value)
    if parsed.scheme not in ("http", "https") or not parsed.netloc:
        raise ValueError("设备地址必须是 http:// 或 https://")
    return value


def flash_bin(device: str, bin_path: Path) -> None:
    data = bin_path.read_bytes()
    boundary = "----OLEDHubOTA"
    body = (
        f"--{boundary}\r\n"
        f'Content-Disposition: form-data; name="firmware"; filename="{bin_path.name}"\r\n'
        "Content-Type: application/octet-stream\r\n\r\n"
    ).encode("utf-8") + data + f"\r\n--{boundary}--\r\n".encode("utf-8")
    emit(f"[烧录] 上传 {bin_path.name} 到 {device}", "无线烧录", str(bin_path))
    request = urllib.request.Request(
        normalize_device(device) + "/api/ota",
        data=body,
        headers={"Content-Type": f"multipart/form-data; boundary={boundary}", "X-OLED-Hub": "1"},
        method="POST",
    )
    try:
        with urllib.request.urlopen(request, timeout=90) as response:
            text = response.read().decode("utf-8", errors="replace")
    except urllib.error.HTTPError as exc:
        text = exc.read().decode("utf-8", errors="replace")
        raise RuntimeError(f"设备拒绝烧录: HTTP {exc.code} {text}") from exc
    emit(f"[完成] 设备响应: {text}", "烧录完成", str(bin_path))


def start_job(target, *args) -> None:
    with state_lock:
        if state["busy"]:
            raise RuntimeError("已有任务正在运行")
        state["busy"] = True
        state["last_error"] = ""
    def runner() -> None:
        try:
            target(*args)
        except Exception as exc:  # noqa: BLE001
            update_state(last_error=str(exc), phase="失败")
            emit(f"[错误] {exc}", "失败")
        finally:
            with state_lock:
                state["busy"] = False
    threading.Thread(target=runner, daemon=True).start()


def job_build_current(device: str, cli_override: str) -> None:
    cli = find_arduino_cli(cli_override)
    bin_path = compile_sketch(DEFAULT_SKETCH, cli)
    flash_bin(device, bin_path)


def job_build_zip(device: str, cli_override: str, data: bytes) -> None:
    src = safe_extract_zip(data)
    sketch = find_sketch(src)
    cli = find_arduino_cli(cli_override)
    bin_path = compile_sketch(sketch, cli)
    flash_bin(device, bin_path)


def job_flash_raw(device: str, data: bytes) -> None:
    if not data.startswith(b"\xe9"):
        raise ValueError("这不像 ESP32 应用固件 .bin")
    work = Path(tempfile.mkdtemp(prefix="oledhub-bin-"))
    bin_path = work / "uploaded.bin"
    bin_path.write_bytes(data)
    flash_bin(device, bin_path)


class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, fmt: str, *args) -> None:
        return

    def do_GET(self) -> None:  # noqa: N802
        parsed = urllib.parse.urlparse(self.path)
        if parsed.path == "/":
            data = HTML.encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
            return
        if parsed.path == "/api/events":
            self.send_response(200)
            self.send_header("Content-Type", "text/event-stream; charset=utf-8")
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            q: queue.Queue[str] = queue.Queue(maxsize=200)
            with state_lock:
                subscribers.append(q)
            try:
                while True:
                    payload = q.get(timeout=20)
                    self.wfile.write(f"data: {payload}\n\n".encode("utf-8"))
                    self.wfile.flush()
            except Exception:
                with state_lock:
                    if q in subscribers:
                        subscribers.remove(q)
            return
        if parsed.path == "/api/device-status":
            query = urllib.parse.parse_qs(parsed.query)
            device = normalize_device(query.get("device", ["http://192.168.4.1"])[0])
            try:
                with urllib.request.urlopen(device + "/api/ota/status", timeout=8) as response:
                    body = json.loads(response.read().decode("utf-8"))
                json_response(self, 200, {"ok": True, **body})
            except Exception as exc:  # noqa: BLE001
                json_response(self, 502, {"ok": False, "error": str(exc)})
            return
        json_response(self, 404, {"ok": False, "error": "未找到接口"})

    def do_POST(self) -> None:  # noqa: N802
        parsed = urllib.parse.urlparse(self.path)
        query = urllib.parse.parse_qs(parsed.query)
        device = query.get("device", ["http://192.168.4.1"])[0]
        cli = query.get("cli", [""])[0]
        try:
            if parsed.path == "/api/build-current":
                start_job(job_build_current, device, cli)
            elif parsed.path == "/api/build-zip":
                start_job(job_build_zip, device, cli, read_body(self))
            elif parsed.path == "/api/flash-bin":
                start_job(job_flash_raw, device, read_body(self))
            else:
                json_response(self, 404, {"ok": False, "error": "未找到接口"})
                return
            json_response(self, 202, {"ok": True})
        except Exception as exc:  # noqa: BLE001
            json_response(self, 400, {"ok": False, "error": str(exc)})


def main() -> None:
    parser = argparse.ArgumentParser(description="OLED Hub 源码烧录助手")
    parser.add_argument("--host", default="127.0.0.1", help="监听地址；手机访问可用 0.0.0.0")
    parser.add_argument("--port", type=int, default=8765, help="监听端口")
    args = parser.parse_args()
    server = http.server.ThreadingHTTPServer((args.host, args.port), Handler)
    print(f"OLED Hub 源码烧录助手: http://{args.host}:{args.port}/")
    if args.host in ("0.0.0.0", "::"):
        print("手机访问时请打开电脑在同一网络下的实际 IP 地址。")
    server.serve_forever()


if __name__ == "__main__":
    main()
