# Source-geometry camera protection

The reconstructed maps previously allowed the chase camera to pass behind or through original building, sign, terrain and bridge polygons. The coarse driveable surface alone could not detect those visual obstructions. This pass adds a private, ROM-only spatial index of the existing original static display meshes. It does not add or remove any map face, modify its palette, or change collision/physics/racing data.

`tools/build_vrd32x_camera.py` indexes actual world-space triangles/quads in 256-unit cells from the existing generated scene header. The 27,958 included faces contain the five static courses and fixed scenery/gate first poses; local-space moving parts and alternate animation poses are excluded. The production C query tests the car-roof-to-camera segment against two-sided source triangles, shortens the camera with a 20-unit dominant-axis clearance, and eases its return. A very short safe segment temporarily switches to the driver's view and hides the player model. A maximum segment reach bounds the work after distant crashes. The camera query is not a new vehicle collision engine or an exact Sega camera implementation. Genuine 3D mesh occlusion, rather than authored obstacle boxes, determines the obstruction.

## Rebuild and verify

```
python tools/build_vrd32x_camera.py --scene-header ../PrivateBuildData/vrd32x_sh2_scene_data.h --out ../PrivateBuildData/vrd32x_camera_data.h --report ../Evidence/source-camera-index.json
bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData build/replica
python tools/test_vrd32x_camera.py --data ../PrivateBuildData --out ../Evidence
python tools/test_vrd32x_camera_render.py --data ../PrivateBuildData --out ../Evidence
```

All 3,964 fixed-position source-camera rays match the independent full-map reference exactly. 155 views shortened (57 sufficiently short for temporary driver view); 3,809 other rasterizer comparisons remain pixel identical. Zero low-color (<4 unique RGB colors) views after protection, versus one before; the prior Bay Bridge case improved from 3 to 45 colors. Zero display-list overflows. Host-rendered evidence shows before/after comparisons at selected route nodes; it is not emulator video.

All 15 host-controller Arcade laps completed (69,798 physics steps, 30 checkpoints, no road misses or crashes). All five compiled ARM/MMIO sessions passed 180 frames each. Eleven additional legacy host tests passed. The ARM harness is not a full emulator and its timing is synthetic. There is no physical hardware FPS measurement. Original MD background layers, exact Sega AI/rules and lighting, soft-body reliability, and moving-prop camera collision remain outstanding. Do not publish private generated assets or the source commercial cartridge.
