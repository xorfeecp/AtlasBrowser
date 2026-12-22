#!/bin/bash
# cut.sh <main|vertical> <out dir> <quality> <audio.wav> <final.mp4>   renders in pieces with four workers, resumes where it stopped, then joins and adds sound
set -e; N=$1; D=$2; Q=$3; A=$4; O=$5; mkdir -p $D; cd "$(dirname "$0")"; [ $N = main ] && L=71 || L=29.5; export LP_NUM_THREADS=1
python3 - $L > $D/list.txt <<P
import sys
L=float(sys.argv[1]); t=0
while t<L-1e-6: print(f"{t:g} {min(L,t+2):g} {int(t/2):03d}"); t+=2
P
xargs -P 4 -L 1 bash -c '[ -f '$D'/$2.ok ] || { python3 render.py '$N' $0 $1 '$D'/$2.mkv '$Q' > '$D'/$2.log 2>&1 && touch '$D'/$2.ok; }' < $D/list.txt
awk '{print "file '"'"'" $3 ".mkv'"'"'"}' $D/list.txt > $D/join.txt
[ -n "$O" ] && ffmpeg -y -loglevel error -f concat -safe 0 -i $D/join.txt -i $A -map 0:v -map 1:a -vf "format=yuv420p" -c:v libx264 -preset ${PRESET:-slow} -crf ${CRF:-14} -profile:v high -colorspace bt709 -color_primaries bt709 -color_trc bt709 -color_range tv -c:a aac -b:a 320k -ar 48000 -movflags +faststart -shortest $O
echo finished
