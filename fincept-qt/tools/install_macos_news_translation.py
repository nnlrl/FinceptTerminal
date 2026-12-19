"""Install the optional HY-MT1.5 offline headline runtime on Apple Silicon.

Run with Python 3.11+ and uv. Pass the edition's application data root as the
only argument. This does not change either of the terminal's Python environments.
Model terms: https://huggingface.co/tencent/HY-MT1.5-1.8B-GGUF/blob/main/License.txt
"""
import argparse
import hashlib
from pathlib import Path
import platform
import shutil
import subprocess
import tempfile
from urllib.request import urlopen

MODEL = "https://huggingface.co/mlx-community/HY-MT1.5-1.8B-4bit/resolve/f6911967a04cfbeb2246a164fe1af5da2cc093ad/"
LICENSE = "https://huggingface.co/tencent/HY-MT1.5-1.8B-GGUF/resolve/265b2e615a7dc9b06c435dc878829ad99a512ba2/License.txt"
FILES = {
    "generation_config.json": "3586ba4829d9769b89523523cb562f2e894c519274f8a0e9b970287a0b1388a9",
    "special_tokens_map.json": "bb9f59990034dae326581b9c62471523975417869f78a244b7ae2ce8cbb085eb",
    "chat_template.jinja": "b7491ec0e9c869dfce20f2176758099bf248d979dd05530ede99deb21698acee",
    "config.json": "df046a3ae56955265e881691ec53cd600339e86c9abc0c465a21efb61a3bbbd7",
    "README.md": "1b9319a90e19c1f48c3c4b6a9e71ca613d97e1834af3f14f63d810ab793a71e8",
    "model.safetensors.index.json": "6026955be1656bf6cf7b9ffd56aac91c88287ba13fbab8b9f140655464b9de4b",
    "tokenizer_config.json": "53bd8581b601a8ee9caefeb988207de50b3fc0b733295bdf5ad68dec4cc0b07c",
    "tokenizer.json": "b475bbef1b0b2fd57dcb865332b546475bd1ede2deb3bb91bafd0c047a8a530a",
    "model.safetensors": "0a6ebd73fc9be7887e92c46b38f274ef3d04534bad05affd34db50f9b3e0ee4b",
    "LICENSE.txt": "d7d9db858500ac9073f4b5decef8e208454357226f535f65079ce4376047569f",
}


def verify(model: Path) -> None:
    for name, digest in FILES.items():
        with (model / name).open("rb") as stream:
            if hashlib.file_digest(stream, "sha256").hexdigest() != digest:
                raise ValueError(f"Model file verification failed: {name}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("--verify", action="store_true", help="Check installed model files without network access")
    args = parser.parse_args()
    root = args.root.resolve()
    destination = root / "news-translation"
    if args.verify:
        verify(destination / "model")
        return
    python = root / "venv-numpy2/bin/python"
    if (platform.system(), platform.machine()) != ("Darwin", "arm64") or not python.is_file():
        parser.error("Requires Apple Silicon and the terminal's managed Python environment")
    if destination.exists():
        parser.error(f"Installation already exists: {destination}")
    with tempfile.TemporaryDirectory(dir=root) as scratch:
        runtime = Path(scratch) / "runtime"
        model = runtime / "model"
        model.mkdir(parents=True)
        for name in FILES:
            url = LICENSE if name == "LICENSE.txt" else MODEL + name
            with urlopen(url, timeout=120) as response, (model / name).open("wb") as output:
                shutil.copyfileobj(response, output)
        verify(model)
        subprocess.run(
            ["uv", "pip", "install", "--python", python, "--target", runtime / "lib", "--only-binary", ":all:",
             "mlx-lm==0.32.2", "mlx==0.33.0", "transformers==5.27.1"],
            check=True,
        )
        runtime.chmod(0o700)
        runtime.rename(destination)


if __name__ == "__main__":
    main()
