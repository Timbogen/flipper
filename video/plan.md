# VOID product video

28 seconds, vertical 9:16, 1080 x 1920 at 60 fps.

**Idea:** a black and white film with one colour, the red LAUNCH button. The real
world is white, the game is black, and the cuts flip between the two. The
cabinet has no sound, so the rhythm comes from recorded button clicks. Synth
bass and pulse are made from scratch, so there is no music licence.

The cut is the `shots` list in [edit.swift](edit.swift), the soundtrack is
[music.c](music.c) and the game scenes come from [capture.c](capture.c). Run
`video/build.sh` to make `video/build/void.mp4` from the clips in
`video/footage/`. Both folders stay out of Git. The last step makes the smaller
`site/assets/void.mp4` and its still picture, which the website shows.

| Time | Picture |
|---|---|
| 0-2.5 | The website's dotted planet, VOID, "Deep space pinball" |
| 2.5-4.75 | Dissolves into the same planet on the real screen |
| 4.75-5.5 | START |
| 5.5-9.5 | LAUNCH held and released, the camera follows the ball |
| 9.5-20.5 | Hands, buttons and game scenes on the beat, second launch, multiball, Raider, last ball lost |
| 20.5-21 | Black, silence |
| 21-24.5 | Side logo, whole cabinet |
| 24.5-28 | End card |

The music runs at 120 beats per minute, so the cuts sit on half seconds. The START
shot comes in a quarter second early, so that the press lands on the beat.
Filmed shots have the pixel frame, black that breaks up like the header of the
website. Rendered scenes fill the picture. Filmed shots are cropped to show
little of the desk. A press of LAUNCH is only shown when its ball is fired in the same shot.
