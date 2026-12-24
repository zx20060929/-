"""《三塔之村》Agent 自动化测试 Python 客户端（仅标准库）。

用法示例：
    from agent_client import AgentClient
    with AgentClient.launch(out_dir="C:/temp/tt_run") as c:
        c.observe()
        c.ui("new_game")
        c.ui("skip_story")
        c.move_to("anchor:ANCHOR_Windwatch_gate_enter", tolerance=0.8)

协议见 docs/Agent自动化测试说明.md。所有动作通过游戏内 PlaytestAgent 注入真实输入/相机，
debug 命令单独记录到 commands.jsonl 与 debug_calls。
"""
from __future__ import annotations

import json
import os
import pathlib
import socket
import subprocess
import tempfile
import time
from typing import Any, Callable, Optional

REPO_ROOT = pathlib.Path(__file__).resolve().parents[3]
DEFAULT_EXE = REPO_ROOT / "代码" / "ThreeTower" / "x64" / "Release" / "ThreeTower.exe"
DEFAULT_TIMEOUT = 180.0
STARTUP_TIMEOUT = 90.0


class AgentError(RuntimeError):
    def __init__(self, code: str, message: str, data: Optional[dict] = None):
        super().__init__(f"{code}: {message}")
        self.code = code
        self.message = message
        self.data = data


def _pick_free_port() -> int:
    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    try:
        s.bind(("127.0.0.1", 0))
        return int(s.getsockname()[1])
    finally:
        s.close()


class AgentClient:
    def __init__(
        self,
        exe: Optional[pathlib.Path | str] = None,
        out_dir: Optional[pathlib.Path | str] = None,
        save_path: Optional[pathlib.Path | str] = None,
        timeout: float = DEFAULT_TIMEOUT,
        verbose: bool = False,
        extra_args: Optional[list[str]] = None,
    ):
        self.exe = pathlib.Path(exe) if exe else DEFAULT_EXE
        if not self.exe.is_absolute():
            self.exe = (REPO_ROOT / self.exe).resolve()
        self.owns_out_dir = out_dir is None
        if out_dir is None:
            self.out_dir = pathlib.Path(tempfile.mkdtemp(prefix="threetower_agent_"))
        else:
            self.out_dir = pathlib.Path(out_dir).resolve()
            self.out_dir.mkdir(parents=True, exist_ok=True)
        self.shots_dir = self.out_dir / "shots"
        self.shots_dir.mkdir(parents=True, exist_ok=True)
        self.save_path = pathlib.Path(save_path) if save_path else (self.out_dir / "save.json")
        self.timeout = timeout
        self.verbose = verbose
        self.extra_args = list(extra_args or [])
        self.proc: Optional[subprocess.Popen] = None
        self.sock: Optional[socket.socket] = None
        self._file = None
        self._req_id = 0
        self._stdout_file = None
        self._stderr_file = None
        self._cmd_log = None
        self.debug_calls: list[dict] = []
        self.last_snapshot: Optional[dict] = None
        self._port = 0

    # ------------------------------------------------------------------ 生命周期
    def launch(self) -> "AgentClient":
        if self.proc is not None:
            return self
        if not self.exe.exists():
            raise FileNotFoundError(f"ThreeTower.exe not found: {self.exe}")
        self._port = _pick_free_port()
        stdout_path = self.out_dir / "game_stdout.log"
        stderr_path = self.out_dir / "game_stderr.log"
        self._stdout_file = open(stdout_path, "w", encoding="utf-8", errors="replace")
        self._stderr_file = open(stderr_path, "w", encoding="utf-8", errors="replace")
        self._cmd_log = open(self.out_dir / "commands.jsonl", "w", encoding="utf-8")
        args = [
            str(self.exe),
            "--agent",
            "--port",
            str(self._port),
            "--save",
            str(self.save_path),
            *self.extra_args,
        ]
        self._log(f"[launch] {' '.join(args)} (cwd={REPO_ROOT})")
        self.proc = subprocess.Popen(
            args,
            cwd=str(REPO_ROOT),
            stdout=self._stdout_file,
            stderr=self._stderr_file,
        )
        deadline = time.monotonic() + STARTUP_TIMEOUT
        last_err: Optional[Exception] = None
        while time.monotonic() < deadline:
            if self.proc.poll() is not None:
                raise AgentError(
                    "STARTUP",
                    f"game exited during startup with code {self.proc.returncode}\n{self._log_tail()}",
                )
            try:
                self.sock = socket.create_connection(("127.0.0.1", self._port), timeout=1.0)
                self.sock.settimeout(self.timeout)
                break
            except OSError as e:
                last_err = e
                time.sleep(0.1)
        if self.sock is None:
            self.close(force=True)
            raise AgentError("STARTUP", f"could not connect to agent port {self._port}: {last_err}")
        self._file = self.sock.makefile("rwb", buffering=0)
        hello = self._cmd("hello")
        self._log(f"[hello] mode={hello.get('mode')} scene={hello.get('scene')}")
        return self

    def close(self, quit_cmd: bool = True, force: bool = False) -> None:
        if force:
            self.sock = None
            self._file = None
        elif self._file is not None and quit_cmd:
            try:
                self._cmd("quit")
            except Exception:
                pass
        for obj in (self._file, self.sock, self._cmd_log, self._stdout_file, self._stderr_file):
            try:
                if obj is not None:
                    obj.close()
            except Exception:
                pass
        self._file = None
        self.sock = None
        self._cmd_log = None
        self._stdout_file = None
        self._stderr_file = None
        if self.proc is not None:
            try:
                self.proc.wait(timeout=8)
            except subprocess.TimeoutExpired:
                self.proc.kill()
                self.proc.wait(timeout=5)
            self.proc = None

    def __enter__(self) -> "AgentClient":
        return self.launch()

    def __exit__(self, exc_type, exc, tb) -> None:
        self.close()

    # ------------------------------------------------------------------ 底层
    def _log(self, msg: str) -> None:
        if self.verbose:
            print(msg, flush=True)

    def _log_tail(self, lines: int = 15) -> str:
        parts = []
        for name in ("game_stderr.log", "game_stdout.log"):
            p = self.out_dir / name
            if p.exists():
                try:
                    text = p.read_text(encoding="utf-8", errors="replace").splitlines()
                    parts.append(f"--- {name} (tail) ---\n" + "\n".join(text[-lines:]))
                except Exception:
                    pass
        return "\n".join(parts)

    def _cmd(self, cmd: str, params: Optional[dict] = None) -> dict:
        if self._file is None:
            raise AgentError("DISCONNECTED", "agent connection is not open")
        self._req_id += 1
        rid = self._req_id
        payload = {"id": rid, "cmd": cmd, "params": params or {}}
        started = time.monotonic()
        try:
            self._file.write((json.dumps(payload, ensure_ascii=False) + "\n").encode("utf-8"))
            line = self._file.readline()
        except (OSError, socket.timeout) as e:
            raise AgentError("DISCONNECTED", f"{cmd} I/O failed: {e}\n{self._log_tail()}")
        if not line:
            code = self.proc.poll() if self.proc else None
            raise AgentError(
                "DISCONNECTED",
                f"{cmd}: game disconnected (exit={code})\n{self._log_tail()}",
            )
        elapsed = time.monotonic() - started
        try:
            resp = json.loads(line.decode("utf-8"))
        except Exception as e:
            raise AgentError("PROTOCOL", f"{cmd}: invalid JSON response: {e}: {line[:300]!r}")
        if self._cmd_log is not None:
            summary = {
                "t": round(time.monotonic(), 3),
                "id": rid,
                "cmd": cmd,
                "params": params or {},
                "ok": bool(resp.get("ok")),
                "wall": round(elapsed, 3),
            }
            if not resp.get("ok"):
                summary["error"] = resp.get("error")
            self._cmd_log.write(json.dumps(summary, ensure_ascii=False) + "\n")
            self._cmd_log.flush()
        if not resp.get("ok"):
            err = resp.get("error") or {}
            raise AgentError(
                str(err.get("code", "UNKNOWN")),
                str(err.get("message", "command failed")),
                resp.get("data") if isinstance(resp.get("data"), dict) else None,
            )
        data = resp.get("data")
        if isinstance(data, dict) and "mode" in data:
            self.last_snapshot = data
        return data

    # ------------------------------------------------------------------ 基础命令
    def hello(self) -> dict:
        return self._cmd("hello")

    def observe(self) -> dict:
        return self._cmd("observe")

    def step(
        self,
        frames: int = 1,
        dt: float = 1.0 / 60.0,
        actions: Optional[list[str]] = None,
        move: Optional[list[float]] = None,
        look_at: Any = None,
        look: Optional[dict] = None,
        screenshot: Optional[str] = None,
    ) -> dict:
        p: dict[str, Any] = {"frames": frames, "dt": dt}
        if actions:
            p["actions"] = actions
        if move is not None:
            p["move"] = move
        if look_at is not None:
            p["look_at"] = look_at
        if look is not None:
            p["look"] = look
        if screenshot is not None:
            p["screenshot"] = screenshot
        return self._cmd("step", p)

    def look_at(self, target: Any) -> dict:
        return self._cmd("look_at", {"target": target})

    def move_to(
        self,
        target: Any,
        tolerance: float = 0.35,
        timeout: float = 15.0,
        waypoints: Optional[list[Any]] = None,
        jump: bool = False,
        screenshot: Optional[str] = None,
    ) -> dict:
        p: dict[str, Any] = {
            "target": target,
            "tolerance": tolerance,
            "timeout": timeout,
            "jump": jump,
        }
        if waypoints is not None:
            p["waypoints"] = waypoints
        if screenshot is not None:
            p["screenshot"] = screenshot
        return self._cmd("move_to", p)

    def cast(
        self,
        target: Any,
        element: Optional[str] = None,
        mode: str = "basic",
        wait: float = 4.0,
        screenshot: Optional[str] = None,
        hold_s: Optional[float] = None,
    ) -> dict:
        p: dict[str, Any] = {"target": target, "mode": mode, "wait": wait}
        if element:
            p["element"] = element
        if hold_s is not None:
            p["hold_s"] = hold_s
        if screenshot is not None:
            p["screenshot"] = screenshot
        return self._cmd("cast", p)

    def interact(
        self,
        id: Optional[str] = None,
        approach: bool = True,
        close_diary: bool = True,
    ) -> dict:
        p: dict[str, Any] = {"approach": approach, "close_diary": close_diary}
        if id:
            p["id"] = id
        return self._cmd("interact", p)

    def ui(self, action: str) -> dict:
        return self._cmd("ui", {"action": action})

    def wait(self, seconds: float, screenshot: Optional[str] = None) -> dict:
        p: dict[str, Any] = {"seconds": seconds}
        if screenshot:
            p["screenshot"] = screenshot
        return self._cmd("wait", p)

    def screenshot(self, name_or_path: str) -> str:
        path = pathlib.Path(name_or_path)
        if not path.is_absolute():
            path = self.shots_dir / (name_or_path if name_or_path.lower().endswith(".png") else name_or_path + ".png")
        path.parent.mkdir(parents=True, exist_ok=True)
        self._cmd("screenshot", {"path": str(path)})
        return str(path)

    def debug(self, op: str, **kwargs: Any) -> dict:
        params = {"op": op, **kwargs}
        rec = {"op": op, "params": kwargs}
        self.debug_calls.append(rec)
        data = self._cmd("debug", params)
        self._log(f"[debug] {op} {kwargs} -> ok")
        return data

    # ------------------------------------------------------------------ 组合辅助
    def wait_for(
        self,
        predicate: Callable[[dict], bool],
        timeout: float = 30.0,
        poll_frames: int = 3,
        description: str = "condition",
    ) -> dict:
        """按虚拟时间推进并轮询快照直到 predicate 为真；返回命中的快照。"""
        deadline = time.monotonic() + timeout
        sim_elapsed = 0.0
        while True:
            obs = self.observe()
            if predicate(obs):
                return obs
            if time.monotonic() > deadline:
                raise AgentError("TIMEOUT", f"wait_for timed out: {description}", obs)
            obs = self.step(frames=poll_frames)
            sim_elapsed += poll_frames / 60.0
            if predicate(obs):
                return obs
            if sim_elapsed > timeout:
                raise AgentError("TIMEOUT", f"wait_for virtual timeout: {description}", obs)
