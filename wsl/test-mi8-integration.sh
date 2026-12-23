set -eu
cd "$(dirname "$0")/.."
out=$1
root="${DIPPER_PROJECT_ROOT:-$HOME/dipper-xnu}"
c=source/fixes/camera
g=source/fixes/gnss
test_case(){
    local name=$1
    shift
    cc -std=gnu11 -Wall -Wextra -Werror -Wno-unused-function -Wno-misleading-indentation -O1 -g -no-pie -fsanitize=address,undefined "$@" -lm -o "$out/$name"
    ASAN_OPTIONS=detect_leaks=0 "$out/$name"
    echo "PASS $name"
}
test_case heading tests/test-mi8-heading.c
test_case declination tests/test-mi8-declination.c source/fixes/compass/magnetic-declination.c
test_case camera-resources "$c/test-mi8-camera-resources.c"
test_case camera-tpg "$c/test-mi8-camera-tpg.c"
test_case camera-mode -I"$c" "$root/tools/tests/test-mi8-camera-mode.c" "$c/mi8_imx363_mode.c"
test_case bcm-link "$g/test_bcm_link.c" "$g/bcm_link.c" "$g/bcm_ssi.c"
test_case geni-spi "$g/test_geni_spi.c" "$g/geni_spi.c" "$g/bcm_ssi.c"
test_case location-policy "$g/test_location_policy.c"
python3 tests/test-mi8-ufs.py
python3 tests/test-mi8-radio.py
