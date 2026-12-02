#!/usr/bin/env bash
# Render an episode and assemble the upload-ready mp4 with its ARG layer.
#   horror/build.sh horror/episodes/e01_unit_4b.json [--preview]
set -euo pipefail
EP="$1"; shift || true
ID=$(python3 -c "import json,sys;print(json.load(open(sys.argv[1]))['id'])" "$EP")
OUT="build/horror/$ID"; mkdir -p "$OUT/frames"
HERE="$(cd "$(dirname "$0")" && pwd)"
N=$(python3 -c "import json,sys;print(len(json.load(open(sys.argv[1]))['shots']))" "$EP")
FPS=$(python3 -c "import json,sys;print(json.load(open(sys.argv[1])).get('fps',24))" "$EP")
run() { if [ -z "${DISPLAY:-}" ] && command -v xvfb-run >/dev/null; then xvfb-run -a "$@"; else "$@"; fi; }

for ((i=0; i<N; i++)); do
  [ -n "${SKIP_RENDER:-}" ] || run blender -b --factory-startup -P "$HERE/render.py" -- "$EP" "$OUT/frames" --shot "$i" "$@"
  ffmpeg -loglevel error -y -framerate "$FPS" -i "$OUT/frames/shot$(printf %02d $i)_%04d.png" \
    -vf "noise=alls=7:allf=t,eq=saturation=0.85" -c:v libx264 -crf 17 -pix_fmt yuv420p "$OUT/shot$i.mp4"
  echo "file 'shot$i.mp4'" >> "$OUT/list.tmp"
done
mv "$OUT/list.tmp" "$OUT/list.txt"
ffmpeg -loglevel error -y -f concat -safe 0 -i "$OUT/list.txt" -c copy "$OUT/picture.mp4"
DUR=$(ffprobe -v error -show_entries format=duration -of csv=p=0 "$OUT/picture.mp4")

# ARG layer, all in post (never as in-world text, which we can't make look real):
#  - a 2-frame hex flash at the time given in arg_clues.frame_flash
#  - room tone: brown noise + 60 Hz mains hum, with an 18.4 kHz Morse tone underneath
#    that only shows up in a spectrogram.
IFS=$'\t' read -r FLASH HEX MORSE < <(python3 - "$EP" <<'PY'
import json,sys
e=json.load(open(sys.argv[1])); c=e["arg_clues"]; f=c["frame_flash"]
t=sum(s["seconds"] for s in e["shots"][:f["shot"]])+f["second"]
M={'A':'.-','B':'-...','C':'-.-.','D':'-..','E':'.','F':'..-.','G':'--.','H':'....','I':'..','J':'.---','K':'-.-','L':'.-..','M':'--','N':'-.','O':'---','P':'.--.','Q':'--.-','R':'.-.','S':'...','T':'-','U':'..-','V':'...-','W':'.--','X':'-..-','Y':'-.--','Z':'--..','0':'-----','1':'.----','2':'..---','3':'...--','4':'....-','5':'.....','6':'-....','7':'--...','8':'---..','9':'----.'}
# morse -> ffmpeg volume expression of on/off intervals (unit 0.12 s)
u=0.12; t0=sum(s["seconds"] for s in e["shots"][:2])+min(1,e["shots"][2]["seconds"]/3) if len(e["shots"])>2 else 1.0; parts=[]; x=t0
for w in c.get("morse","ROOM 7").split():
    for ch in w:
        for sym in M[ch]:
            d=u if sym=='.' else 3*u; parts.append(f"between(t,{x:.2f},{x+d:.2f})"); x+=d+u
        x+=2*u
    x+=4*u
print(f"{t:.3f}", f["hex"].replace(" ","\\ "), "+".join(parts) or "0", sep="\t")
PY
)
ffmpeg -loglevel error -y -i "$OUT/picture.mp4" \
  -f lavfi -t "$DUR" -i "anoisesrc=color=brown:amplitude=0.08:r=48000" \
  -f lavfi -t "$DUR" -i "sine=f=60:r=48000" \
  -f lavfi -t "$DUR" -i "sine=f=18400:r=48000" \
  -filter_complex "[2]volume=0.05[h];[3]volume='0.02*($MORSE)':eval=frame[m];[1][h][m]amix=3:normalize=0,lowpass=f=20000[a];\
[0]drawtext=fontfile=/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf:text=$HEX:fontcolor=white@0.9:fontsize=h/14:x=(w-tw)/2:y=(h-th)/2:box=1:boxcolor=black:enable='between(t,$FLASH,$FLASH+2/$FPS)'[v]" \
  -map "[v]" -map "[a]" -c:v libx264 -crf 17 -pix_fmt yuv420p -c:a aac -b:a 192k "$OUT/$ID.mp4"
echo "done: $OUT/$ID.mp4"
