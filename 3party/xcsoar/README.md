# XCSoar flight core (Maps&Fly)

`XCSoar/` is the [XCSoar](https://github.com/XCSoar/XCSoar) repository as a submodule at a fixed commit,
`fmt/` the fmt version XCSoar builds with. `CMakeLists.txt` builds only XCSoar's calculation core into the
static library `xcsoar_core` (no UI, drivers, terrain loader or weather). The app reaches it only through
`libs/flight`.

- `generated/MathTables.h`: output of `XCSoar/tools/GenerateSineTables.cpp`. After a submodule update run
  `clang++ -std=c++20 -IXCSoar/src -IXCSoar/src/Engine XCSoar/tools/GenerateSineTables.cpp -o /tmp/gst && /tmp/gst > generated/MathTables.h`.
- `glue/`: XCSoar functions that the app replaces (log file, translations).

Still provided by later work packages (linking code that uses them fails until then):
- `RasterMap` (terrain height, line of sight): E3, from the Organic Maps `.twm` terrain.
- `EGM96::LookupSeparation` (geoid): E2.
- `InputEvents::processGlideComputer`, `Message::AddMessage` (XCSoar UI notifications): E2/E5.
- `Logger`, `IGCWriter`, `GRecord` (IGC logger): E7.
