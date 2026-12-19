# Asset credits

The repository's [MIT License](LICENSE) applies to Stillfield-authored source code. It does not change the terms of bundled dependencies or credited assets below. Preserve their notices and terms when redistributing a modified build.

- The alpine panorama in `public/assets/nightfall-alps.png` was generated with OpenAI image generation for Stillfield. The lake surface, airborne sparks, fire, logs and surrounding terrain are rendered in the app.
- `direct/fire1.pcm` and `direct/fire2.pcm` are processed versions of [wood fire 1 by TimBahrij](https://freesound.org/people/TimBahrij/sounds/191579/) and [Crackling Fire by Sauron974](https://freesound.org/people/Sauron974/sounds/204348/). The recordings are CC0. [Source URLs and processing notes](direct/fire-sources.txt) are also packaged in the app.
- `direct/hearth.bin` contains packed maps for [Pine Bark](https://polyhaven.com/a/pine_bark), [Rock 3](https://polyhaven.com/a/rock_3) and [Forest Ground 03](https://polyhaven.com/a/forrest_ground_03) from [Poly Haven’s CC0 collection](https://polyhaven.com/en/license). To regenerate, put the 1K JPG diffuse, OpenGL normal and displacement maps in a directory and run `node direct/pack_hearth.cjs <directory>` with FFmpeg on the path.
- `direct/fire-tiles.bin` is procedural. `python direct/make_fire_tiles.py` regenerates it with NumPy and SciPy.
- [Khronos OpenXR Android loader 1.1.49](https://repo.maven.apache.org/maven2/org/khronos/openxr/openxr_loader_for_android/1.1.49/openxr_loader_for_android-1.1.49.aar) is bundled as `direct/sdk/openxr.aar`. Its [Apache 2.0 license](direct/sdk/LICENSE) is included in the repository and the APK.
- The [preview image](docs/campfire.png) and [silent video](docs/campfire.mp4) were rendered offscreen with synthetic input using the full Quest 3 graphics settings. They contain no participant data.
