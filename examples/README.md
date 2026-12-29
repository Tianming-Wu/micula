# Interactive examples

On Windows, configure from the repository root and build the program you want to read.

```powershell
cmake -S . -B build -DMICULA_BUILD_EXAMPLES=ON
cmake --build build --config Release --target micula-gallery
./build/Release/micula-gallery.exe
```

Visual Studio puts executables in `Release/`. Single-configuration Ninja builds put them in the build directory.

| Target | Start here |
| --- | --- |
| `micula-gallery` | [Window](gallery/main.cpp), [inputs](gallery/inputs.cpp), [cards](gallery/cards.cpp), [colors](gallery/colors.cpp), [dialogs and shortcuts](gallery/actions.cpp) |
| `micula-settings` | [Settings pages and a folder picker](settings/settings.cpp) |
| `micula-tabs-demo` | [Caption buttons, detachable tabs and navigation](tabs/tabs.cpp) |
| `micula-collections` | [Page switching](collections/main.cpp), [list](collections/list.cpp), [tree](collections/tree.cpp) |
| `micula-chart-demo` | [Live data and queries](chart/chart.cpp), [radial charts](chart/radial.cpp) |
| `micula-local-drag` | [Inventory and reordering](local-drag/local_drag.cpp) |
| `micula-localization-demo` | [Language switching](localization/localization.cpp) |
| `micula-text-styling` | [Syntax highlighting and rich text](text_styling/demo.cpp) |
| `micula-vector-icons` | [Animated icons](vector_icon/demo.cpp) |
| `micula-viewport3d` | [2D and 3D navigation](viewport3d/demo.cpp) with MSVC |

Build `micula-text-drag` explicitly for [cross-process drag and drop](../docs/drag-drop.md).
The optional [GLB viewer](glb/README.md) requires MSVC and `MICULA_BUILD_GLB_PREVIEW=ON`.
