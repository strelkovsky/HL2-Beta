# BSP archive integration test

`bsp_archive_test.cpp` loads an actual `filesystem_stdio.dll` and exercises its public
`IFileSystem` interface. `make_bsp_fixture.py` generates a BSP 19 with a stored ZIP
a loose file beside it, and two numbered ZIP files; the fixture contains no game assets.
The test covers search-path IDs, archive and loose-file priority, removal,
simultaneous file searches closed in different orders, and de-duplication
of wildcard results across search paths. BSP search paths are tested for `GAME`
filtering, case-insensitive map extensions, removal and remounting. It also checks writing, renaming,
deleting and creating directories, including exact and overlong path boundaries.

From the repository root in an x86 VS 2022 developer command prompt, build the
Debug `filesystem_stdio` project into an isolated directory and copy the matching
`tier0.dll` and `vstdlib.dll` next to it. Then, for example:

```bat
python src_main\filesystem\tests\make_bsp_fixture.py build\audit_filesystem_bsp\fixture.bsp
cl /nologo /EHsc /MDd /D_DEBUG /DWIN32 /D_WINDOWS /I src_main\public /Fe:build\audit_filesystem_bsp\bin\bsp_archive_test.exe /Fo:build\audit_filesystem_bsp\bin\bsp_archive_test.obj src_main\filesystem\tests\bsp_archive_test.cpp
build\audit_filesystem_bsp\bin\bsp_archive_test.exe <absolute-path-to-filesystem_stdio.dll> <absolute-path-to-fixture.bsp>
```

The executable also supports real maps: append two paths within the embedded ZIP
and two paths to independently extracted expected files, in that order. It reads
the two entries alternately and compares their bytes and end-relative seeks.
