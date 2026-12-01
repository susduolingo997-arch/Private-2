"""Print a GitHub Actions matrix splitting an episode into frame chunks.
    python3 horror/shards.py EPISODE.json [frames_per_chunk]"""
import json, sys
ep = json.load(open(sys.argv[1]))
n = int(sys.argv[2]) if len(sys.argv) > 2 else 24
fps = ep.get("fps", 24)
inc = []
for i, s in enumerate(ep["shots"]):
    total = int(s["seconds"] * fps)
    for a in range(1, total + 1, n):
        inc.append({"shot": i, "start": a, "end": min(a + n - 1, total)})
print(json.dumps({"include": inc}))
