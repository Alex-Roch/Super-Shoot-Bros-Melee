// scripts/<name>.shader: a cheap skybox that also lights the map.
// Six images env/mysky/sky_rt, _bk, _lf, _ft, _up, _dn (256 or 512 square).
// q3map_sunExt: red green blue intensity degrees elevation deviation samples
// q3map_skylight: intensity iterations (soft fill light from the sky)
textures/skies/mysky
{
	qer_editorimage env/mysky/sky_ft
	surfaceparm sky
	surfaceparm noimpact
	surfaceparm nolightmap
	surfaceparm nomarks
	q3map_sunExt 1 0.95 0.85 140 35 55 2 16
	q3map_skylight 60 3
	skyparms env/mysky/sky - -
}
