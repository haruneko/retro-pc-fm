import re
from pathlib import Path
d=(Path(__file__).resolve().parents[3]/'docs/DESIGN.md').read_text(encoding='utf-8')
for p in (r'.{25}181.{15}',r'.{15}185 個.{10}',r'.{15}189.{12}'): print(re.findall(p,d))
