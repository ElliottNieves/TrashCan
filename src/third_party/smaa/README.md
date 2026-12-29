# SMAA 1× integration

These files come from [iryoku/smaa at 71c806a](https://github.com/iryoku/smaa/tree/71c806a838bdd7d517df19192a20f0c61b3ca29d). See [LICENSE.txt](LICENSE.txt) for copyright and permission terms. The shader is `SMAA.hlsl`. The lookup tables are the upstream `Textures/AreaTex.h` and `Textures/SearchTex.h`.

The renderer uses the High preset with colour edges, blending weights and neighbourhood blending. The settings overlay is drawn afterwards. There is no temporal history. The build script maps the original sampler declarations to the static samplers in the D3D12 root signature without modifying the upstream files.

To regenerate `probe/smaa_shaders.inc` after editing `probe/smaa_pass.hlsl` or updating the upstream shader, run these commands from the project root in PowerShell.

```powershell
. ./env.ps1
python -B probe/build_smaa.py
```

Rebuild the player after regeneration. The player uses the embedded shader bytecode and does not require FXC at run time.
