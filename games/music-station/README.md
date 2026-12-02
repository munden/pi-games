# Music Station

Nine instruments from alto sax to zither, three venues (a city loft, a park pavilion, a private music room) and ten
play-along songs. Touch an instrument and it plays; pick a picture and the next note glows and waits.

- **Instruments** (A to Z): Alto Sax, Tuned Drums, Handpan, Kalimba, Marimba, Piano, Tubular Bells, Xylophone, Zither.
  All are tuned to the same ten notes (C major, C4 to E5; the drums an octave lower), so every song works on every one.
- **Sound**: synthesised once at start-up with physical models (`src/synth.c`): modal bars, additive handpan and piano,
  Karplus-Strong zither, formant-filtered looped sax, tuned membrane drums. About 4 MB of PCM, played back with `pg_sample_*`.
- **Songs** (all traditional / public domain): Twinkle Twinkle, Ode to Joy, Mary Had a Little Lamb, Frere Jacques,
  Hot Cross Buns, Row Row Row Your Boat, Old MacDonald, London Bridge, Jingle Bells, When the Saints.
  The note to hit glows and bobs, the one after it is faintly lit, a strip of beads shows the progress; wrong notes just play.
  The green play button plays the song by itself with the notes lighting in time; any touch of the instrument stops it.
- **Look**: the rooms are ray traced once at start-up (sun and moon shadow rays, ambient occlusion, one coloured bounce, practical lamps)
  for eight times of the day; the per-vertex colours are blended live over a five-minute day. The floor reflects the instrument.
- **Buttons** (left column: previous instrument, venue, sun/moon = jump ahead in the day; right column: next instrument, songs, listen).
- Developer overrides for screenshots: `MS_VENUE=0..2`, `MS_DAY=0..1`, `MS_INST=0..8` (environment variables, read once at start).

Not verified on the real device: frame time, touch feel, audio loudness and the sound itself (only checked numerically).
