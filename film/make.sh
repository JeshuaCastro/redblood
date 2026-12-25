#!/bin/sh
# Renders the film to film.mp4 (or the path given) in 4K, with a 1080p copy beside it.
# Needs Blood 0.0.22 and ffmpeg.
set -eu
cd "$(dirname "$0")"
out=${1:-film.mp4}
small=${out%.mp4}-1080p.mp4
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
blood build -o "$work/film"
"$work/film" sound "$work/film.wav"
video="-c:v libx264 -pix_fmt yuv420p -colorspace bt709 -color_primaries bt709 -color_trc bt709"
rest="-c:a aac -b:a 256k -movflags +faststart -shortest"
# $video and $rest are lists of options, so they are split on purpose.
"$work/film" frames | ffmpeg -v error -y -f rawvideo -pix_fmt rgb24 -s 3840x2160 -r 60 -i - -i "$work/film.wav" \
    -filter_complex "[0:v]split[a][b];[a]scale=out_color_matrix=bt709:out_range=tv[big];[b]scale=1920:1080:flags=area:out_color_matrix=bt709:out_range=tv[small]" \
    -map "[big]" -map 1:a $video -preset medium -crf 17 $rest "$out" \
    -map "[small]" -map 1:a $video -preset medium -crf 15 $rest "$small"
echo "wrote $out and $small"
