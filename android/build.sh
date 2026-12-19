#!/bin/bash
# Frente 2: build do esqueleto SDL3 (hello). Mesmo ambiente local dos
# outros portes. Uso: ./build.sh [assembleDebug|assembleRelease]
set -e
cd "$(dirname "$0")"
export JAVA_HOME="$HOME/workspace/toolchains/jdk"
export PATH="$JAVA_HOME/bin:$PATH"
export ANDROID_HOME="$HOME/workspace/toolchains/android-sdk"
export ANDROID_SDK_ROOT="$ANDROID_HOME"
export GRADLE_USER_HOME="$HOME/workspace/.gradle-home"
export JAVA_TOOL_OPTIONS="-Djava.net.preferIPv4Stack=true"
export GRADLE_OPTS="-Xmx1536m -Dfile.encoding=UTF-8 -Djava.net.preferIPv4Stack=true -Djavax.net.ssl.trustStore=$HOME/workspace/.gradle-home/truststore.jks -Djavax.net.ssl.trustStorePassword=changeit"

TASK="${1:-assembleDebug}"
echo "START $(date -Is) task=$TASK"
"$HOME/workspace/toolchains/gradle-8.10.2/bin/gradle" "$TASK" --no-daemon --max-workers=1
echo "EXIT=0 $(date -Is)"
find app/build/outputs/apk -name "*.apk" -exec ls -lh {} \;
