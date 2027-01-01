# export-c

`lily export shapes.lil` writes `shapes.h` and `shapes.c`: an ordinary C function for every public function, and a bridge for every function of another library that the program uses. `export.lil` decides and writes all of it. `export.c` only hands it the signatures.

    make MODULES="interpreter export-c"
