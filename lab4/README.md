Linux
dl is the run-time dynamic library loader

cc -o library.so -fPIC -shared library.c
cc -o example -ldl posix_example.c

Instructions below are applicable to Windows (cmd, ps) as well, just remove ./ and replace .so with .dll.

Run with standard implementation:

./example
Running with custom implementation:

./example ./library.so




cc -o library1.so -fPIC -shared library1.c -lm
cc -o library2.so -fPIC -shared library2.c -lm

cc -o program1 program1.c ./library1.so
cc -o program2 program2.c -ldl

./program1
./program2