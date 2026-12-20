# Zux

Simple bytecode compiler/interpreter that still doesn't have a set format down and will break in future updates while building it.

The name is actually from the phonetic sounds from the english word "sucks" as it was initially just a random 12am thought that wasn't made to go anywhere. It today has gone further than initially planned and I'm rather happy with how it's shaping and I am still not going to be super strict in it's process. I want to be able to do certain things with this and so it will progress to a certain degree and the aim is to eventually be able to open a Raylib window.

This was not vibe coded with AI, it's just human slop of decent quality.


## Usage

Uses the [nob.h](https://github.com/tsoding/nob.h) build system so you must bootstrap it first to use it.
Contrary to what github seems to be saying, this is a C project so you need a C compiler.

Linux:
```shell
cc -o nob nob.c
./nob -O run examples
```
Windows (assuming you're in a MSVC dev shell):
```shell
cl.exe /Fe:nob.exe /utf-8 nob.c
.\nob.exe -O run examples
```

Nob builds 2 executables which are `zuxc` and `zuxm` (with a suffix saying the build type) which are the compiler and runner respectively. The compiler generates bytecode based on zux script files which follow a simple mesh of assembly labels/jumps with stack based language features. You can explore the files in the examples folder for a view of the language.
