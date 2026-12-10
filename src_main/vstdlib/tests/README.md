# KeyValues allocator integration test

`keyvalues_alloc_test.cpp` loads `vstdlib.dll` and exercises the exported
`IKeyValuesSystem` interface. It checks mixed allocation sizes, registration
following an existing allocation, freeing, repeated allocations, and symbol lookup.
It does not load or launch the game.

From the repository root in an x86 VS 2022 developer command prompt, build
`vstdlib.vcxproj` into an isolated directory and place the matching `tier0.dll`
next to the test executable. For a Debug build, for example:

```bat
cl /nologo /EHsc /MDd /D_DEBUG /DWIN32 /D_WINDOWS /I src_main\public /Fe:build\audit_keyvalues_alloc\debug\keyvalues_alloc_test.exe /Fo:build\audit_keyvalues_alloc\debug\keyvalues_alloc_test.obj src_main\vstdlib\tests\keyvalues_alloc_test.cpp
build\audit_keyvalues_alloc\debug\keyvalues_alloc_test.exe <absolute-path-to-vstdlib.dll>
```

For Release use `/MD` without `/D_DEBUG` and a matching Release `tier0.dll`.

# Command-line integration test

`commandline_test.cpp` loads `vstdlib.dll` and checks exact argument matching,
case handling, values in quotes, repeated arguments, response files, large inputs
argument limits, and exact removal and replacement through the exported
`ICommandLine` interface. Compile and run it using the same Debug or
Release runtime and matching `tier0.dll` as the allocator test above.

```bat
cl /nologo /EHsc /MDd /D_DEBUG /DWIN32 /D_WINDOWS /I src_main\public /Fe:build\audit_commandline\debug\commandline_test.exe /Fo:build\audit_commandline\debug\commandline_test.obj src_main\vstdlib\tests\commandline_test.cpp
build\audit_commandline\debug\commandline_test.exe <absolute-path-to-vstdlib.dll>
```
