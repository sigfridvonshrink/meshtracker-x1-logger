// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// Host tests of src/core: `make -C firmware/test`. No device, no real track: every position is made up.
#include "test_common.h"

int main(int argc, char **argv) {
    if (argc > 1) imagePath = argv[1];
    if (argc > 3) mine_ = atoi(argv[2]), parts_ = atoi(argv[3]);
    test_codec();
    test_tracklog();
    test_drive();
    test_receiver();
    test_epo();
    test_baro();
    test_clock();
    test_protocol();
    test_battery();
    test_batterylog();
    test_light();
    printf("part %d: %d checks, %d failed\n", mine_, checks, fails);
    return fails ? 1 : 0;
}
