#!/bin/sh
# Build the RPM in the Sailfish OS Platform SDK container on a remote Docker host
# and copy it back to ./output/. Runs the unit tests first (under the SDK's qemu).
#
#   tools/build-on-jaska.sh            # host "jaska" from ~/.ssh/config
#   BUILD_HOST=jaskavpn tools/build-on-jaska.sh
#
# Env: BUILD_HOST (jaska), SFOS_VERSION (4.6.0.13, as CI), ARCH (aarch64), SKIP_TESTS=1
set -e

HOST=${BUILD_HOST:-jaska}
SFOS=${SFOS_VERSION:-4.6.0.13}
ARCH=${ARCH:-aarch64}
TARGET="SailfishOS-$SFOS-$ARCH"
IMAGE="coderus/sailfishos-platform-sdk-$ARCH:$SFOS"
REMOTE_DIR=build-harbour-crypto-charts

cd "$(dirname "$0")/.."
mkdir -p output

echo ">> sending sources to $HOST:$REMOTE_DIR"
tar -czf - src qml icons tests tools rpm translations harbour-crypto-charts.pro harbour-crypto-charts.desktop \
    | ssh -o BatchMode=yes "$HOST" "rm -rf ~/$REMOTE_DIR && mkdir -p ~/$REMOTE_DIR/src-in ~/$REMOTE_DIR/out \
        && chmod 777 ~/$REMOTE_DIR/out && tar -xzf - -C ~/$REMOTE_DIR/src-in"

echo ">> building $TARGET in $IMAGE"
ssh -o BatchMode=yes "$HOST" "cd ~/$REMOTE_DIR && docker run --rm --privileged \
    -e SKIP_TESTS='${SKIP_TESTS:-}' -v \"\$PWD:/share\" '$IMAGE' \
    /bin/bash /share/src-in/tools/sdk-build.sh /share/src-in /share/out '$TARGET'"

echo ">> fetching RPM"
ssh -o BatchMode=yes "$HOST" "cd ~/$REMOTE_DIR/out && tar -cf - *.rpm" | tar -xf - -C output
ls -l output
