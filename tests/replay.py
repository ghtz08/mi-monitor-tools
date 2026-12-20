"""仅将本地 HDMI 1 样本的前台和电视记录传给 JVM 测试。"""
import base64
import json
from pathlib import Path

for name in ("passive3", "passive4"):
    path = Path("captures") / name / "samples.jsonl"
    if path.exists():
        for row in path.read_text().splitlines():
            obj = json.loads(row)
            print(*(base64.b64encode(obj[key].encode()).decode() for key in ("front", "tv")))
