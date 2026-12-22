# Building from source

You need Windows, Visual Studio with the C++ x86 tools ("Desktop development with C++"), and CMake (included with Visual Studio). Everything else is in this repository.

```
powershell -ExecutionPolicy Bypass -File build.ps1 -Only full
```

The results are in `build\full\Release`:
- `RE6UltimateTrainer.asi`: the trainer
- `RE6CharacterSwitch.asi`: the stand-alone character switch

An `.asi` file is a normal 32-bit DLL that Ultimate ASI Loader loads into the game.

## Libraries
[Dear ImGui](https://github.com/ocornut/imgui) by Omar Cornut (MIT) draws the menu. [MinHook](https://github.com/TsudaKageyu/minhook) by Tsuda Kageyu (BSD 2-Clause) hooks the game's functions. Both are in `vendor` with their licences.

## Tests (optional)
`bash tests/run.sh path/to/BH6.exe` needs Git Bash and your own copy of the game executable, which is not included.

Fan-made. Not affiliated with or endorsed by Capcom.
