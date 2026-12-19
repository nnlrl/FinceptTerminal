"""Offline headline translation. Launch with -I -S -B -u and a local runtime directory."""
import json
import os
from pathlib import Path
import re
import sys


def translate(model, tokenizer, generate, title: str, target: str) -> str:
    if not title.strip() or len(title) > 1000 or target not in ("en", "zh-CN"):
        return ""
    # Do not let publisher text insert chat-template control tokens.
    title = title.replace("<｜", "< ｜")
    instruction = (
        "将以下新闻标题翻译为简体中文，注意只需要输出翻译后的结果，不要额外解释："
        if target == "zh-CN" else
        "Translate the following news headline into English, without additional explanation."
    )
    prompt = tokenizer.apply_chat_template(
        [{"role": "user", "content": f"{instruction}\n\n{title}"}],
        tokenize=True, add_generation_prompt=True,
    )
    result = generate(model, tokenizer, prompt=prompt, max_tokens=192, verbose=False).strip()
    if not result or "\n" in result or "<｜" in result or result == title.strip():
        return ""
    han = re.search(r"[\u3400-\u9fff]", result)
    if target == "zh-CN" and not han:
        return ""
    if target == "en" and (han or not re.search(r"[a-zA-Z]", result)):
        return ""
    return result


def main(runtime: Path) -> None:
    # Isolate dependencies from the trading and data-science environments. Never
    # fetch a model on demand or execute code supplied by a model repository.
    sys.path.insert(0, str(runtime / "lib"))
    os.environ.update(HF_HUB_OFFLINE="1", TOKENIZERS_PARALLELISM="false")
    from mlx_lm import generate, load

    model_path = runtime / "model"
    if not (model_path / "model.safetensors").is_file():
        raise FileNotFoundError("Local headline model is missing")
    model, tokenizer = load(str(model_path), tokenizer_config={"trust_remote_code": False})
    for line in sys.stdin.buffer:
        request = json.loads(line)
        try:
            result = translate(model, tokenizer, generate, request["title"], request["target"])
        except Exception:
            # Let the caller decide whether the network fallback is still allowed.
            result = ""
        print(json.dumps({"id": request["id"], "text": result}), flush=True)


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve())
