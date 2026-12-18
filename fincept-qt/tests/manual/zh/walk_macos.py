"""Run an isolated smoke test and a companion QA object on an already-built macOS tree."""
import argparse
import datetime
import hashlib
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import tempfile


APP = Path("FinceptTerminal.app")
BINARY = APP / "Contents/MacOS/FinceptTerminal"
HERE = Path(__file__).resolve().parent


def build_probe(build, destination):
    # Compile a single extra object, preserving the original main(), auth checks and routes.
    meta = next(entry for entry in json.loads((build / "compile_commands.json").read_text())
                if "FinceptTerminal.dir/Unity/" in entry["file"]
                and "/app/ScreenSmokeTest.cpp" in Path(entry["file"]).read_text())
    flags = shlex.split(meta["command"])
    obj = destination / "visual_walk.o"
    subprocess.run(flags[:flags.index("-o")] + ["-c", str(HERE / "visual_walk.cpp"), "-o", str(obj)],
                   cwd=build, check=True)
    command = subprocess.check_output(["ninja", "-t", "commands", "FinceptTerminal"], cwd=build, text=True)
    link = shlex.split(command.splitlines()[-1].split(" && ")[1])
    if Path(link[link.index("-o") + 1]) != BINARY:
        raise ValueError("Unexpected link command")
    shutil.copytree(build / APP, destination / APP,
                    ignore=lambda path, names: ["FinceptTerminal"] if Path(path).name == "MacOS" else [])
    link[link.index("-o") + 1] = str(destination / BINARY)
    link.insert(1, str(obj))
    subprocess.run(link, cwd=build, check=True)


def launch(binary, profile, output, *, smoke=False, expected="zh_CN", switch="", narrow=False, news=False):
    output.mkdir()
    home, data = profile / "home", profile / "data"
    for directory in [home, data]:
        directory.mkdir(exist_ok=True, parents=True)
    env = {"PATH": "/usr/bin:/bin:/usr/sbin:/sbin", "TMPDIR": str(profile), "HOME": str(home),
           "CFFIXED_USER_HOME": str(home), "FINCEPT_DATA_DIR": str(data), "LANG": "en_US.UTF-8"}
    # Keep local Unix-domain IPC. No Internet access, listening on IP or outbound orders.
    policy = "(version 1)(allow default)(deny network* (local ip))(deny network* (remote ip))"
    args = ["sandbox-exec", "-p", policy, str(binary), "-AppleLanguages", "(en)", "-AppleLocale", "en_US"]
    if smoke:
        args.append("--smoke-test")
    else:
        env.update(WALK_OUTPUT=str(output), WALK_EXPECT=expected, WALK_SWITCH=switch)
        if os.environ.get("WALK_ONLY"):
            env.update(WALK_ONLY=os.environ["WALK_ONLY"])
        if news:
            env.update(WALK_NEWS="1")
        if narrow:
            env.update(WALK_NARROW="1", FINCEPT_THEME="Light")
    with (output / "process.log").open("w") as log:
        result = subprocess.run(args, env=env, stdout=log, stderr=subprocess.STDOUT, cwd=profile, timeout=160)
    print(output.name, result.returncode, flush=True)
    return result.returncode


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("build", type=Path)
    cli.add_argument("--news", action="store_true", help="run the standalone controlled news scenarios (no-auth only)")
    args = cli.parse_args()
    build = args.build.resolve()
    work = Path(tempfile.mkdtemp(prefix="walk-", dir=os.environ.get("TMPDIR"))).resolve()
    print(work, flush=True)
    binary = build / BINARY
    manifest = {"build": str(build), "sha256": hashlib.sha256(binary.read_bytes()).hexdigest(),
                "built": datetime.datetime.fromtimestamp(binary.stat().st_mtime).astimezone().isoformat(),
                "tested": datetime.datetime.now().astimezone().isoformat()}
    (work / "manifest.json").write_text(json.dumps(manifest, indent=2))
    smoke = launch(binary, work / "clean", work / "smoke", smoke=True)
    build_probe(build, work)
    profile = work / "preferences"
    probe = work / BINARY
    if args.news:
        if "FINCEPT_NO_AUTH:BOOL=ON" not in (build / "CMakeCache.txt").read_text():
            cli.error("--news requires a no-auth build")
        normal = launch(probe, profile, work / "restored", news=True)
        narrow = launch(probe, work / "separate", work / "narrow", news=True, narrow=True)
        return max(map(abs, [smoke, normal, narrow]))
    english = launch(probe, profile, work / "first", switch="en")
    chinese = launch(probe, profile, work / "english", expected="en", switch="zh_CN")
    standard = launch(probe, profile, work / "restored")
    narrow = launch(probe, work / "separate", work / "narrow", narrow=True)
    return max(map(abs, [smoke, english, chinese, standard, narrow]))


if __name__ == "__main__":
    raise SystemExit(main())
