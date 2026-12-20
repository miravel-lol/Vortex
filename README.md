# Vortex (Geode mod)

Starter mod for Geometry Dash with a menu button ("Vortex" button in the main menu),
noclip and speedhack. Builds for Windows and Android via GitHub Actions.

## Build (no local setup needed)

1. Create an empty repository on GitHub.
2. Upload everything from this folder (keep the `.github` folder!).
3. Open the Actions tab -> "Build Geode Mod" -> wait for it to finish.
4. Download the "Build Output" artifact: it contains a `.geode` file.
5. Put the `.geode` file into the `geode/mods` folder of the game
   (Windows) or install it through Geode on Android.

The mod id is `miravel.vortex` and the developer is `Miravel` (see `mod.json`).

## Safe mode

By default, while noclip or speedhack is on, level completions are not saved.
You can turn this off in the mod settings.
