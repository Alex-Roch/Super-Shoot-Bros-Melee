// Optional. A plain 256x256 image hud/atlas.tga (or .png) needs no shader:
// 2D images load without mipmaps or picmip. Use a shader only for effects;
// it must keep nopicmip and nomipmaps or r_picmip 1 halves the atlas.
// The HUD tints regions with the seat colour (rgbGen vertex).
hud/atlas
{
	nopicmip
	nomipmaps
	{
		clampmap hud/atlas.tga
		blendFunc blend
		rgbGen vertex
		alphaGen vertex
	}
}
