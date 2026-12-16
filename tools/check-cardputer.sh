#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../firmware/cardputer-adv"
export IDF_COMPONENT_MANAGER=0
[[ ${IDF_TARGET-esp32s3} == esp32s3 ]] || { echo "Expected esp32s3" >&2; exit 1; }
export IDF_TARGET=esp32s3
smoke=n
diag=n
case ${1-} in
    interactive) ;;
    smoke) smoke=y ;;
    diagnostics) diag=y ;;
    *) echo "Expected interactive, smoke or diagnostics" >&2; exit 2 ;;
esac
# Disposable per-run paths. Docker --rm drops them with the container.
out=$(mktemp -d /tmp/basalt-adv.XXXXXXXX)
printf 'Temporary config %s/sdkconfig, defaults %s/variant.defaults, build %s/build\n' "$out" "$out" "$out"
cat > "$out/variant.defaults" <<EOF
CONFIG_BASALT_SD_SMOKE=$smoke
CONFIG_BASALT_MOCK_NETWORK=$diag
CONFIG_BASALT_BATTERY_MV=$diag
EOF
idf.py -B "$out/build" -DSDKCONFIG="$out/sdkconfig" \
    -DSDKCONFIG_DEFAULTS="$PWD/sdkconfig.defaults;$out/variant.defaults" build size
grep -Fx 'CONFIG_IDF_TARGET="esp32s3"' "$out/sdkconfig"
grep -Fx 'CONFIG_IDF_TARGET_ESP32S3=y' "$out/sdkconfig"
grep -Fx 'CONFIG_ESPTOOLPY_FLASHSIZE_8MB=y' "$out/sdkconfig"
grep -Fx 'CONFIG_ESPTOOLPY_FLASHSIZE="8MB"' "$out/sdkconfig"
grep -Fx 'CONFIG_ESP_MAIN_TASK_STACK_SIZE=16384' "$out/sdkconfig"
while IFS='=' read -r key expected; do
    actual=n
    if grep -Fqx "$key=y" "$out/sdkconfig"; then actual=y; fi
    [[ $actual == "$expected" ]] || { echo "Unexpected $key" >&2; exit 1; }
done < "$out/variant.defaults"
bin="$out/build/basalt_cardputer_adv.bin"
test -s "$bin"
printf '%s esp32s3 application bytes: %s\n' "$1" "$(wc -c < "$bin")"
