#!/bin/bash
# Build and run SY1's tests natively (gcc, Linux or WSL). Writes the presets' sound to out/tests/*.wav.
set -e
cd "$(dirname "$0")"
mkdir -p ../out/tests
gcc -std=gnu11 -O1 -g -Wall -Wextra -Wno-unused-function -Wno-unused-parameter -Wno-missing-field-initializers -fsanitize=address,undefined \
    -I . -I ../sy1 -o ../out/tests/sy1_test sy1_test.c -lm
cd ../out/tests && ./sy1_test "$@"
