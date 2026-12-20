"""先回放公开样本，再读取可选的本地 HDMI 1 快照。"""
import base64
import json
from pathlib import Path


def emit(front, tv):
    print(*(base64.b64encode(text.encode()).decode() for text in (front, tv)))


fixture = Path(__file__).parent / "fixtures" / "hdmi1.txt"
emit(*fixture.read_text(encoding="utf-8").split("\n", 1))

for name in ("passive3", "passive4"):
    path = Path("captures") / name / "samples.jsonl"
    if path.exists():
        with path.open(encoding="utf-8") as rows:
            for row in rows:
                obj = json.loads(row)
                emit(obj["front"], obj["tv"])
