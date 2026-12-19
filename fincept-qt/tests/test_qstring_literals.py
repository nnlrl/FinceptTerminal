"""UTF-8 byte escapes belong in narrow strings, never Qt's UTF-16 literals."""
from pathlib import Path
import re
import unittest


class QStringLiterals(unittest.TestCase):
    def test_no_utf8_byte_sequences_in_ui_literals(self):
        src = Path(__file__).resolve().parents[1] / "src"
        literal = re.compile(r'(?:QStringLiteral\s*\(\s*|\bu)"((?:[^"\\]|\\.)*)"')
        utf8 = re.compile(r"(?<!\\)\\x[c-f][0-9a-f]\\x[89ab][0-9a-f]", re.IGNORECASE)
        failures = []
        for path in sorted(src.rglob("*")):
            if path.suffix not in {".h", ".cpp", ".mm"}:
                continue
            text = path.read_text(encoding="utf-8")
            for match in literal.finditer(text):
                if utf8.search(match[1]):
                    line = text.count("\n", 0, match.start()) + 1
                    failures.append(f"{path.relative_to(src)}:{line} {match[1]}")
        self.assertFalse(failures, "Use Unicode characters or code points:\n" + "\n".join(failures))


if __name__ == "__main__":
    unittest.main()
