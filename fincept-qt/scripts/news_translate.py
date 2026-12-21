"""Offline news translation. Launch with -I -S -B -u and a local runtime directory."""
import json
import os
from pathlib import Path
import re
import sys


LANGUAGES = {
    "en": "English", "zh-CN": "Simplified Chinese", "zh-TW": "Traditional Chinese",
    "id": "Indonesian", "vi": "Vietnamese", "tr": "Turkish", "de": "German",
    "pt": "Brazilian Portuguese", "es": "Spanish", "fr": "French", "it": "Italian",
}


def translate(model, tokenizer, stream_generate, title: str, target: str, detail: bool = False) -> str:
    if not title.strip() or len(title) > 1000 or target not in LANGUAGES:
        return ""
    # Do not let publisher text insert chat-template control tokens.
    title = title.replace("<｜", "< ｜")
    kind = "news text" if detail else "news headline"
    instruction = f"Translate the following {kind} into {LANGUAGES[target]}, without additional explanation."
    if target == "zh-CN":
        kind = "新闻内容" if detail else "新闻标题"
        instruction = f"将以下{kind}翻译为简体中文，注意只需要输出翻译后的结果，不要额外解释："
    prompt = tokenizer.apply_chat_template(
        [{"role": "user", "content": f"{instruction}\n\n{title}"}],
        tokenize=True, add_generation_prompt=True,
    )
    pieces = []
    finished = False
    for part in stream_generate(model, tokenizer, prompt=prompt, max_tokens=512 if detail else 192):
        pieces.append(part.text)
        finished = part.finish_reason == "stop"
    if not finished:  # Do not display a truncated body or cache a partial headline.
        return ""
    result = "".join(pieces).strip()
    if not result or (not detail and "\n" in result) or "<｜" in result or result == title.strip():
        return ""
    han = re.search(r"[\u3400-\u9fff]", result)
    if target.startswith("zh-") and not han:
        return ""
    if target == "en" and (han or not re.search(r"[a-zA-Z]", result)):
        return ""
    return result


def main(runtime: Path) -> None:
    # Isolate dependencies from the trading and data-science environments. Never
    # fetch a model on demand or execute code supplied by a model repository.
    sys.path.insert(0, str(runtime / "lib"))
    os.environ.update(HF_HUB_OFFLINE="1", TOKENIZERS_PARALLELISM="false")
    from mlx_lm import load, stream_generate

    model_path = runtime / "model"
    if not (model_path / "model.safetensors").is_file():
        raise FileNotFoundError("Local headline model is missing")
    model, tokenizer = load(str(model_path), tokenizer_config={"trust_remote_code": False})
    for line in sys.stdin.buffer:
        request = json.loads(line)
        try:
            result = translate(model, tokenizer, stream_generate, request["title"], request["target"],
                               request.get("detail", False))
        except Exception:
            # A failed request leaves the original visible.
            result = ""
        print(json.dumps({"id": request["id"], "text": result}), flush=True)


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve())
