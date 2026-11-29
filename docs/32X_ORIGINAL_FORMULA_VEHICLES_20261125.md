# Original Formula vehicle import

The owner ROM is verified before extraction. Original SH-2 Formula display model at ROM offset 0x2BDAE6 (201 faces; 281 input vertices, 257 distinct quantized vertices). Opponent model table at 0x158E4 points to four original color rows and three distances; SDRAM model references are resolved via ROM offset 0x280000 corresponding to 0x0603C000. The middle and far models are used (four each, 30 and 2 faces respectively); near bodies lack separate wheel geometry and are not used. Formula palette patch follows the table at 0x3AE38; source colors at 0x3AE44 overlay entries 32–95. Existing map palette indices and geometry remain intact. Model orientation and center are adjusted for the GBA coordinate system; scale /48 matches the collision footprint. Soft-body retains its previous deforming model. Normals use baked lighting, not exact dynamic Sega lighting.

See tools/build_vrd32x_vehicle.py --help for private extraction. Rebuild using tools/build_sh2_gba_llvm.sh. Compare with the saved baseline from Source/ using:

```sh
python3 tools/test_vrd32x_vehicle_render.py --old ../Evidence/VehicleComparisonBaseline --data ../PrivateBuildData --out build/vehicle-comparison
```

The final test logs are in Evidence/vehicle-final-*.log. The ARM harness is a limited instruction/MMIO simulator, not a full GBA emulator. The depth optimization retained all sampled pixels. In 1537/3964 maximum-distance synthetic views the reserved display-list threshold was reached; one artificial Bay Bridge view was low-color in both versions. No full emulator or hardware timing claim is made. No proprietary cartridge binary is included.
