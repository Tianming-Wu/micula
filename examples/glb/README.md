# Static GLB preview

On Windows with MSVC and the Windows SDK, run from the worktree root.

```powershell
cmake -S . -B build/glb -DMICULA_BUILD_GLB_PREVIEW=ON
cmake --build build/glb --config Release --target micula-glb
build/glb/examples/glb/Release/micula-glb.exe
```

The option defaults to off. The first configure downloads pinned, hash-checked copies of
[cgltf](https://github.com/jkuhlmann/cgltf) and [MikkTSpace](https://github.com/mmikk/MikkTSpace)
to the build tree. Their licenses are in the downloaded sources. Models stay outside this project.

The turntable keeps world Y upright, including during view cube transitions. Left drag
to orbit, right drag or Alt-drag to pan, scroll to zoom, and double-click to reset.
Uncheck the upright option to enable free rotation and right-drag roll. Turning the
lock back on preserves the viewing direction, zoom and pivot while clearing roll.
The Open button replaces the current model for this session.

## Single-file preview

Startup checks an explicit GLB path, then a raw appended GLB, then Win32 RCDATA
resource 301. With no model, interactive launch opens the file picker after enabling
per-monitor DPI awareness. No temporary model file is written.

For a local copy, use a clean, unsigned Release viewer with no existing overlay.
In cmd.exe, from a folder containing the viewer and the model, run

```bat
copy /b "micula-glb.exe"+"model.glb" "preview.exe"
```

The GLB 2.0 header must start immediately after the viewer and declare exactly
the remaining length. Use a new output name. Do not append to an already bundled
viewer. The model remains readable as ordinary data. Keep private assets local.

For a build-time resource instead, use a separate build directory. The generated
RC file references the source path without copying the original into the repository.

```powershell
cmake -S . -B build/glb-resource -DMICULA_BUILD_GLB_PREVIEW=ON -DMICULA_GLB_MODEL="D:/models/sample.glb"
cmake --build build/glb-resource --config Release --target micula-glb
```

Both --smoke and --render accept an omitted model path to test the embedded data.
They return 6 if no model is available, so automated tests never block on a picker.

The loader expects a GLB with one untransformed static node, one indexed triangle primitive,
opaque metallic-roughness material, POSITION, NORMAL, TEXCOORD_0 and three embedded WIC-readable
images (base color, tangent normal and metallic-roughness). The sample uses repeat sampling.
No external buffers or images are loaded. Limits are 256 MiB per file, 2 million triangles and
8192 pixels per texture dimension. This is a prototype for known local samples.

When tangents are absent the viewer computes MikkTSpace per corner. It converts the glTF
front axis to the Micula view convention, flips tangent handedness and normalizes model size.
Only the base color is decoded as sRGB. The other maps use linear values, with metal in B and
roughness in G. The checkboxes allow comparison to geometric normals or a fixed nonmetallic
material with roughness 0.65. Three camera-relative lights and a hemisphere ambient term
approximate studio lighting. There are no cast shadows, environment reflections, animation
or Blender color-management emulation. Loading and tangent generation run on the UI thread.

For local checks, replace the two example paths below. The render command writes a front view,
a fixed orthographic detail, two material comparisons and four channel views using the prefix.

```powershell
$viewer = 'build/glb/examples/glb/Release/micula-glb.exe'
& $viewer --smoke 'D:\models\sample.glb'
& $viewer --render 'build/glb/check' 'D:\models\sample.glb'
```
