"""Launch each untrusted strategy in a fresh, bounded local Docker container."""

from importlib.metadata import version
import json
import os
from pathlib import Path
import re
import selectors
import shutil
import signal
import subprocess
import sys
import tempfile
import time
from uuid import uuid4

from .protocol import UserError
from .sandbox_settings import DEFAULT_TIMEOUT_SECONDS, IMAGE, MEMORY_BYTES, PID_LIMIT

WORKER_FILES = (
    "__init__.py", "engine.py", "market_data.py", "protocol.py", "sandbox_settings.py",
    "sandbox_worker.py", "sources/__init__.py", "strategy.py",
)
MAX_REPORT_BYTES = 32 * 1024 * 1024
MAX_LOG_BYTES = 64 * 1024
CLEANUP_SECONDS = 5
CREATE_SECONDS = 3


def unavailable(message: str, output: bytes = b"") -> UserError:
    return UserError("sandbox_unavailable", message, details=output_details(output))


def output_details(output: bytes) -> dict:
    return {"output": output[-4096:].decode("utf-8", errors="replace")}


def remaining(deadline: float) -> float:
    seconds = deadline - time.monotonic()
    if seconds <= 0:
        raise subprocess.TimeoutExpired("Nautilus sandbox", 0)
    return seconds


def call(docker: list[str], env: dict, deadline: float, *args: str) -> subprocess.CompletedProcess:
    return subprocess.run(
        [*docker, *args], env=env, stdin=subprocess.DEVNULL, capture_output=True,
        timeout=remaining(deadline), check=False,
    )


def verified_command(docker: list[str], env: dict, deadline: float, *args: str) -> str:
    result = call(docker, env, deadline, *args)
    if result.returncode:
        raise unavailable("Docker rejected the sandbox setup.", result.stderr)
    return result.stdout.decode("utf-8").strip()


def local_docker(env: dict, deadline: float) -> list[str]:
    if not (sys.platform == "darwin" or sys.platform.startswith("linux")):
        raise unavailable("The Nautilus sandbox requires a local Docker engine on macOS or Linux.")
    docker = shutil.which("docker") or str(Path.home() / ".docker" / "bin" / "docker")
    if not os.access(docker, os.X_OK):
        raise unavailable("Docker is required to run a Nautilus strategy.")
    host = verified_command([docker], env, deadline, "context", "inspect",
                            "--format", "{{.Endpoints.docker.Host}}")
    if not host.startswith("unix:///") or not Path(host.removeprefix("unix://")).is_socket():
        raise unavailable("The Nautilus sandbox requires a local Docker Unix socket.")
    return [docker, "--host", host]


def image_id(docker: list[str], env: dict, deadline: float) -> str:
    capabilities = verified_command(
        docker, env, deadline, "info", "--format",
        "{{.OSType}} {{.CgroupVersion}} {{.MemoryLimit}} {{.SwapLimit}} {{.PidsLimit}}",
    )
    if capabilities != "linux 2 true true true":
        raise unavailable("Docker must provide Linux cgroup v2 memory, swap and process limits.")
    ref = os.environ.get("FINCEPT_NAUTILUS_SANDBOX_IMAGE_ID", IMAGE)
    if ref != IMAGE and not re.fullmatch(r"sha256:[0-9a-f]{64}", ref):
        raise unavailable("FINCEPT_NAUTILUS_SANDBOX_IMAGE_ID must be a full local image ID.")
    result = call(docker, env, deadline, "image", "inspect", "--format",
                  '{{.Id}} {{index .Config.Labels "org.fincept.nautilus.sandbox"}}', ref)
    if result.returncode:
        raise unavailable(f"The local Nautilus sandbox image is missing. Provision {IMAGE} before running backtests.",
                          result.stderr)
    parts = result.stdout.decode("utf-8").split()
    if len(parts) != 2 or parts[1] != "1" or not re.fullmatch(r"sha256:[0-9a-f]{64}", parts[0]):
        raise unavailable("The local image is not a provisioned Fincept Nautilus sandbox image.")
    return parts[0]


def stage(root: Path, data, strategy, starting_cash, fixed_fee, seed: int, legacy_equity_timestamps: bool) -> None:
    inputs = root / "inputs"
    package = root / "worker" / "nautilus_backtest"
    source = Path(__file__).resolve().parent
    (package / "sources").mkdir(parents=True)
    for filename in WORKER_FILES:
        shutil.copyfile(source / filename, package / filename)
    inputs.mkdir()
    (inputs / "strategy.py").write_bytes(strategy.source)
    (inputs / "request.json").write_text(json.dumps({
        "instrument": data.instrument.to_dict(),
        "bar_type": str(data.bar_type) if data.bar_type is not None else None,
        "granularity": data.granularity,
        "parameters": strategy.spec["parameters"],
        "starting_cash": str(starting_cash),
        "fixed_fee": str(fixed_fee),
        "seed": seed,
        "legacy_equity_timestamps": legacy_equity_timestamps,
        "nautilus_version": version("nautilus_trader"),
    }, allow_nan=False), encoding="utf-8")
    with (inputs / "market.jsonl").open("w", encoding="utf-8") as stream:
        for event in data.events:
            stream.write(json.dumps(event.to_dict(), allow_nan=False, separators=(",", ":")) + "\n")
    # The bind only exposes these generated trees. The enclosing host directory remains private.
    for directory in (inputs, root / "worker"):
        directory.chmod(0o755)
        for path in directory.rglob("*"):
            path.chmod(0o755 if path.is_dir() else 0o644)


def capture(docker: list[str], env: dict, deadline: float, container: str, log: bytearray) -> tuple[int, bytes]:
    response = bytearray()
    with subprocess.Popen([*docker, "start", "--attach", container], env=env,
                          stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as process:
        try:
            with selectors.DefaultSelector() as selector:
                selector.register(process.stdout, selectors.EVENT_READ, (response, MAX_REPORT_BYTES))
                selector.register(process.stderr, selectors.EVENT_READ, (log, MAX_LOG_BYTES))
                while selector.get_map():
                    for key, _ in selector.select(timeout=remaining(deadline)):
                        chunk = os.read(key.fd, 65536)
                        if not chunk:
                            selector.unregister(key.fileobj)
                            continue
                        destination, limit = key.data
                        room = limit - len(destination)
                        destination.extend(chunk[:room])
                        if len(chunk) > room:
                            raise UserError("strategy_output_limit", "The strategy exceeded its output limit.",
                                            details=output_details(log))
            return process.wait(timeout=remaining(deadline)), bytes(response)
        finally:
            if process.poll() is None:
                process.kill()


def decode_record(response: bytes, log: bytes) -> dict:
    try:
        message = json.loads(response)
    except (ValueError, RecursionError) as exc:
        raise UserError("strategy_crashed", "The sandbox worker did not return a valid result.",
                        details=output_details(log)) from exc
    if isinstance(message, dict):
        code = message.get("code")
        if isinstance(code, str) and code in {
            "sandbox_unavailable", "invalid_strategy", "strategy_crashed", "strategy_data_write_denied",
            "strategy_memory_limit", "strategy_network_denied",
        } and isinstance(message.get("error"), str):
            raise UserError(code, message["error"], details=output_details(log))
        record = message.get("record")
        if (isinstance(record, dict) and record.keys() == {"fills", "metrics", "equity_curve"}
                and isinstance(record["fills"], list) and isinstance(record["equity_curve"], list)
                and isinstance(record["metrics"], dict)):
            return record
    raise UserError("strategy_crashed", "The sandbox worker returned an invalid result.", details=output_details(log))


def timeout_seconds() -> int:
    value = os.environ.get("FINCEPT_NAUTILUS_SANDBOX_TIMEOUT_SECONDS", str(DEFAULT_TIMEOUT_SECONDS))
    if not re.fullmatch(r"[1-9][0-9]{0,2}", value) or int(value) > 300:
        raise unavailable("The sandbox timeout must be an integer between 1 and 300 seconds.")
    return int(value)


def run_isolated(
    data, strategy, starting_cash, fixed_fee, seed: int = 0, *, legacy_equity_timestamps: bool = False,
) -> dict:
    timeout = timeout_seconds()
    deadline = time.monotonic() + timeout
    env = dict(PATH=os.defpath, HOME=str(Path.home()), LANG="C.UTF-8")
    container = None
    name = "fincept-nautilus-" + uuid4().hex
    log = bytearray()
    try:
        docker = local_docker(env, deadline)
        with tempfile.TemporaryDirectory(prefix="fincept-nautilus-", dir="/tmp") as directory:
            root = Path(directory).resolve()
            docker_config = root / "docker-config"
            docker_config.mkdir(mode=0o700)
            # A user Docker config can inject proxy environment variables into new containers.
            docker += ["--config", str(docker_config)]
            image = image_id(docker, env, deadline)
            stage(root, data, strategy, starting_cash, fixed_fee, seed, legacy_equity_timestamps)
            try:
                # Identify the container before it can execute. The in-container watchdog backs
                # up the host deadline if the host CLI or the Docker connection disappears.
                command = ["create", "--name", name, "--pull", "never", "--network", "none",
                           "--read-only", "--cap-drop", "ALL", "--security-opt", "no-new-privileges",
                           "--user", "65534:65534", "--ipc", "none", "--cgroupns", "private",
                           "--pids-limit", str(PID_LIMIT), "--memory", str(MEMORY_BYTES),
                           "--memory-swap", str(MEMORY_BYTES), "--log-driver", "none",
                           "--no-healthcheck", "--workdir", "/worker",
                           "--env", f"PYTHONHASHSEED={seed}", "--env", "HOME=/nonexistent",
                           "--mount", f"type=bind,src={root / 'inputs'},target=/inputs,readonly,bind-recursive=disabled",
                           "--mount", f"type=bind,src={root / 'worker'},target=/worker,readonly,bind-recursive=disabled",
                           "--entrypoint", "/usr/bin/timeout", image, "--signal=KILL", f"{timeout + 3}s",
                           "/usr/local/bin/python", "-Bsu", "-m", "nautilus_backtest.sandbox_worker"]
                # Let the short Docker create complete before handling SIGTERM.
                # Cleanup can then remove the returned ID or the same unique name.
                previous_mask = signal.pthread_sigmask(signal.SIG_BLOCK, {signal.SIGTERM})
                try:
                    identifier = verified_command(docker, env, min(deadline, time.monotonic() + CREATE_SECONDS), *command)
                    if not re.fullmatch(r"[0-9a-f]{64}", identifier):
                        raise unavailable("Docker did not return a container ID.")
                    container = identifier
                finally:
                    signal.pthread_sigmask(signal.SIG_SETMASK, previous_mask)
                code, response = capture(docker, env, deadline, container, log)
                state = json.loads(verified_command(docker, env, deadline, "inspect", "--type", "container",
                                                    "--format", "{{json .State}}", container))
                if state.get("OOMKilled"):
                    raise UserError("strategy_memory_limit", f"The container exceeded its {MEMORY_BYTES // 2**20} MiB memory limit.",
                                    details=output_details(log))
                if state.get("Error") or state.get("Status") in {"created", "running"}:
                    raise unavailable("Docker could not complete the container execution.", log)
                if code != 0 or state.get("ExitCode") != 0:
                    raise UserError("strategy_crashed", f"The sandbox worker exited with status {state.get('ExitCode')}.",
                                    details=output_details(log))
                return decode_record(response, log)
            finally:
                try:
                    # The unique name also covers a create request accepted just before a CLI timeout.
                    call(docker, env, time.monotonic() + CLEANUP_SECONDS, "rm", "--force", container or name)
                except (OSError, subprocess.TimeoutExpired):
                    pass
    except subprocess.TimeoutExpired as exc:
        if container is None:
            raise unavailable("The Docker sandbox did not become ready within its deadline.", log) from exc
        raise UserError("strategy_timeout", f"The sandbox exceeded its {timeout}s wall-clock limit.",
                        details=output_details(log)) from exc
    except (OSError, ValueError) as exc:
        raise unavailable(f"Could not run the Nautilus container: {exc}.", log) from exc
