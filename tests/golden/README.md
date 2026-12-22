# Reference pictures of the gallery

`macos-arm64/<lang>/<id>.png`: the accepted reference pictures of the picture gallery (`tools/gallery/gallery.cpp`, run by
`ctest -R sqn_gallery` and `cmake --build build/product --target gallery`). The reference platform is macOS on Apple Silicon;
other platforms do not compare.

Pictures get here only through a person: judge them on `build/product/gallery/index.html`, then
`python3 tools/gallery/accept.py --from-markdown <result of the page>` (or `all-new`, `all`, a name) and commit. Nothing in the
build or in `tools/live-test/cycle.sh` ever writes here. Details: `docs/PLAN-testautomatik.md`, section 10.
