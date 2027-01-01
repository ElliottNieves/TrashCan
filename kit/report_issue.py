"""Produce a small allowlisted preview or send exactly the reviewed text."""
import ctypes
import http.client
import json
import os
from pathlib import Path
import re
import sys

if __package__:
    from .frame_report import play_report
else:
    from frame_report import play_report

ROOT = Path(__file__).resolve().parents[1]
HOST = "trashcan-reports.gomibako-recomp.workers.dev"
BASES = ("NPUA80247", "NPEA00122", "NPJA00042", "NPHA80058")
AA = ("Off", "FXAA", "MSAA2x", "SMAA", "MSAA4x")


def model(text):
    text = " ".join(text.replace("(R)", "").replace("(TM)", "").split())
    text = text.split(" @ ")[0]
    if re.fullmatch(r"(?:Intel|NVIDIA|AMD|Radeon|Microsoft Basic|Qualcomm|[0-9]+(?:th|rd) Gen Intel)[ A-Za-z0-9.()+-]{1,70}", text):
        return text
    return "unknown"


def hardware():
    if sys.platform != "win32":
        return "Windows 0 / CPU unknown / GPU unknown"
    import winreg
    cpu = gpu = "unknown"
    try:
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE,
                            r"HARDWARE\DESCRIPTION\System\CentralProcessor\0") as k:
            cpu = model(winreg.QueryValueEx(k, "ProcessorNameString")[0])
    except OSError:
        pass

    class Display(ctypes.Structure):
        _fields_ = [("size", ctypes.c_uint), ("name", ctypes.c_wchar*32),
                    ("label", ctypes.c_wchar*128), ("flags", ctypes.c_uint),
                    ("unused", ctypes.c_wchar*256)]

    for index in range(32):
        d = Display()
        d.size = ctypes.sizeof(d)
        if not ctypes.windll.user32.EnumDisplayDevicesW(None, index, ctypes.byref(d), 0):
            break
        if d.flags & 4:  # primary display, no device path or serial number
            gpu = model(d.label)
            break
    return f"Windows {sys.getwindowsversion().build} / CPU {cpu} / GPU {gpu}"


def session_log(root, base, pid):
    # A launcher can have several sessions. Require the exact running PID.
    folder = root/".local"/base/"run"
    for f in sorted(folder.glob("*.settings"), reverse=True)[:8]:
        if not re.fullmatch(r"[0-9]{8}-[0-9]{6}-[0-9]{3}", f.stem):
            continue
        try:
            with f.open("rb") as stream:
                text = stream.read(65536)
            encoding = "utf-16" if text.startswith(b"\xff\xfe") else "utf-8-sig"
            if f"pid={pid} result=interactive" in text.decode(encoding, "replace").splitlines():
                return f.with_suffix(".err")
        except OSError:
            continue
    return None


def recent_and_worst(last, worst):
    # Keep the newest observation even when early loading dominated the
    # session. Skip repeats so a short session has no duplicate entries.
    if not last:
        return []
    return [last] + [row for row in worst if row != last][:2]


def excerpts(path):
    counts = [0, 0, 0]

    def rows(stream):
        for line in stream:
            for i, tag in enumerate(("[d3d-fail]", "[tp-draw-fail]", "[cellAudio]")):
                if line.startswith(tag) and (i != 2 or re.search("error|failed|underrun", line, re.I)):
                    counts[i] += 1
            yield line

    try:
        with path.open(encoding="utf-8-sig", errors="replace") as stream:
            r = play_report(rows(stream))
    except OSError:
        return
    if r["startup_shaders"]:
        yield "Shaders loaded {loaded} compiled {compiled} failed {failed}".format(**r["startup_shaders"])
    if r["startup_pipelines"]:
        yield "Pipelines ready {ready} unavailable {unavailable} failed {failed}".format(**r["startup_pipelines"])
    for gap in recent_and_worst(r["last_gap"], r["largest_gaps"]):
        yield ("Gap frame {id} ms {gap_ms} source {source_wait_ms} display {display_work_ms}"
               " present {present_ms}").format(**gap)
    for slow in recent_and_worst(r["last_slowdown"], r["lowest_rates"]):
        yield ("Slow frame {id} fps {fps} source {source_hz} display {display_work_ms}"
               " present {present_ms} VRAM MiB {vram_mib}/{budget_mib}").format(**slow)
    yield "Errors device {} draw {} audio {}".format(*counts)


def preview(pid, snapshot, root=ROOT):
    base = os.environ.get("TP_BUILD_EDITION")
    if base not in BASES or not re.fullmatch("[0-9]{1,10}", pid):
        raise ValueError("Invalid session")
    assets = os.environ.get("TP_GAME_ASSETS")
    language = os.environ.get("PS3_LANG", "")
    if not re.fullmatch("[a-z]{2}(?:[-_][A-Za-z]{2,4})?", language):
        language = "unknown"
    if not re.fullmatch(r"[0-9]{1,10}(?:,[0-9]{1,10}){12}", snapshot):
        raise ValueError("Invalid snapshot")
    width, height, rate, aa, vrr, shadows, lens, mask, stage, flip, fps, source, peak = map(int, snapshot.split(","))
    if max(width,height)>16384 or rate>1000 or aa>=len(AA) or max(vrr,shadows)>1 or mask>127:
        raise ValueError("Invalid display")
    try:
        parts = (root/"revision.txt").read_text(encoding="utf-8-sig").splitlines()
    except OSError:
        parts = []
    version = next((p for p in parts if re.fullmatch(r"\d{1,3}\.\d{1,3}\.\d{1,4}(?:-dev\.\d{1,5})?", p)), "unknown")
    sha = next((p[:10] for p in parts if re.fullmatch("[a-f0-9]{40}", p)), "")
    lines = [
        ("Build " + version + " " + sha).strip(),
        f"Base {base} / Assets {assets if assets in BASES else base} / Language {language}",
        hardware(),
        f"Display {width}x{height} / Target {rate} / AA {AA[aa]} / VRR {vrr} / Shadows {shadows} / Blur {'Off' if lens==2 else 'Original'}",
        f"Enhanced {int(bool(os.getenv('TP_ART_PACK')))} / Cheats"
        f" {format(mask,'07b')[::-1]} / Stage {stage if stage<100 else 0} / Frame {flip}",
        f"FPS {fps/10:.1f} / Source Hz {source/10:.1f} / Peak ms {peak/10:.1f}",
    ]
    path = session_log(root, base, pid)
    if path:
        lines.extend(excerpts(path))
    return "\n".join(lines)


def send(data):
    if (not isinstance(data,dict) or set(data)!={"category","note","diagnostics"} or
            not all(isinstance(v,str) for v in data.values()) or data["category"] not in ("performance","bug")):
        raise ValueError("Invalid report")
    for key in ("note","diagnostics"):
        data[key] = data[key].replace("\r\n","\n").strip()
    if len(data["note"])>600 or len(data["diagnostics"])>1800:
        raise ValueError("Invalid length")
    if re.search(r"[\x00-\x08\x0b-\x1f\x7f@\x60\u202a-\u202e\u2066-\u2069]|://|www\.|"
                 r"[a-z]:[\\/]|\\\\|/(?:Users|home)/|(?:gh[pousr]_|github_pat_|sk-)[\w-]+|"
                 r"[\w-]+\.(?:com|org|net|ru|io|gg|xyz)\b", data["note"], re.I):
        return 1, "Remove links, paths, @ signs and private details from the note."
    body = json.dumps(data, ensure_ascii=False).encode("utf-8")
    conn = http.client.HTTPSConnection(HOST, timeout=8)
    try:
        conn.request("POST", "/v1/reports", body, {"Content-Type":"application/json","User-Agent":"TrashCan-report/1"})
        response = conn.getresponse()
        if response.status==202:
            receipt = json.loads(response.read(512))
            if receipt.get("queued") is True and re.fullmatch("[a-f0-9]{24}",receipt.get("id","")):
                return 0, "Report queued (" + receipt["id"][:8] + "). Thank you."
        return 1, {422:"Remove links, paths, @ signs and private details from the note.",
                   429:"The report limit has been reached. Please try later.",
                   400:"The service didn’t recognise this report. Check for an update.",
                   503:"Reporting is temporarily unavailable. Please try later."}.get(
                        response.status, "Couldn’t confirm delivery. Please try later.")
    finally:
        conn.close()


def main():
    if len(sys.argv)==4 and sys.argv[1]=="preview":
        sys.stdout.write(preview(*sys.argv[2:]))
        return 0
    if sys.argv[1:]==["send"]:
        try:
            code, message = send(json.loads(sys.stdin.buffer.read(16384).decode("utf-8-sig")))
        except (OSError, ValueError, http.client.HTTPException):
            code, message = 1, "Couldn’t confirm delivery. Check your connection before trying again."
        print(message)
        return code
    return 1


if __name__=="__main__":
    sys.exit(main())
