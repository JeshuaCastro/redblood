# The benchmark film

[Watch it](https://github.com/JeshuaCastro/redblood/releases/tag/film-v1), in 4K or 1080p.

A 47-second film of the results in [`bench/results`](../bench/results), written in Blood.

```sh
./make.sh film.mp4   # needs Blood 0.0.22 and ffmpeg; writes 4K and a 1080p copy, in about 3 minutes on an M1 Pro
```

The program computes every frame and every sound. It reads the published result files, so no benchmark number is typed in by hand. ffmpeg only packs the frames and sound into an MP4, because Blood has no H.264 encoder.

| File | Does |
|---|---|
| `font.blood`, `sprite.blood` | read TrueType outlines and rasterize them with Blood's `svg` package |
| `stage.blood` | light, glow and colour |
| `pool.blood` | the reflecting blood |
| `scenes.blood` | the film, as a function of time |
| `sound.blood` | the soundtrack, with Blood's `audio` packages |
| `data.blood` | the benchmark results |

The look is inspired by the launch film for Blood. Its renderer isn't public, so this one was written from scratch on Blood's published `svg`, `motion`, `timeline`, `image` and `audio` packages.

The fonts in `fonts/` are Playfair (one cut of the variable font, with only the letters of the title), Bodoni Moda (one weight of the variable font), Barlow Condensed and OpenMono, all under the SIL Open Font License included beside them.
