# Content pipeline (docs/CONTENT.md). The engine builds in engine/, the game
# code (QVMs) in game/.

.PHONY: content content-tools content-check clean-content

# compile changed maps, package build/content/zz-newgame-content.pk3, check it
content:
	tools/content/build.sh

# fetch and build q3map2 and bspc into tools/content/
content-tools:
	tools/content/setup.sh

# check content/ (and the compiled maps) without packaging
content-check:
	python3 tools/content/check_assets.py content

clean-content:
	rm -rf build/content
