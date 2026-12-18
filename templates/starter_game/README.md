# Neleo Starter Game

Proyecto plantilla mínimo para crear un juego desde cero usando un Release del SDK **Neleo::Engine** (`neleo-sdk-<version>-wiiu-wut.tar.gz` o `neleo-sdk-<version>-win64-mingw.zip`).

## Compilar en Windows x64 (MinGW-w64 UCRT64)

```bash
cmake -S . -B build-win -G Ninja -DCMAKE_PREFIX_PATH="C:/ruta/al/neleo-sdk-win64"
cmake --build build-win
./build-win/starter_game.exe
```

## Compilar en Nintendo Wii U (devkitPro WUT)

```bash
/opt/devkitpro/portlibs/wiiu/bin/powerpc-eabi-cmake -S . -B build-wiiu -DCMAKE_PREFIX_PATH="/ruta/al/neleo-sdk-wiiu"
cmake --build build-wiiu
```

Genera `build-wiiu/starter_game.rpx` y `build-wiiu/starter_game.wuhb`.
