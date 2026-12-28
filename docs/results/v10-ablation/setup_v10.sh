#!/usr/bin/env bash
# Sets up a fresh cloud machine for v10 runs, with the same paths as the original task
# (run_arm.sh expects /home/claude/work and /home/claude/aykhan28/ota-tsch-scheduler).
# usage: bash setup_v10.sh   (takes ~10 min; log in /home/claude/work/setup.out)
set -x
mkdir -p /home/claude/work /home/claude/aykhan28
cd /home/claude/work
# OpenJDK 25: Cooja's build.gradle needs Java 25 (approved by Aykhan on Dec 26 for this project)
(apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq openjdk-25-jdk-headless) > apt.log 2>&1; echo apt_exit=$?
# Contiki-NG 735e87c (the repo's submodule) + Cooja fabff3e
[ -d contiki-ng ] || git clone https://github.com/contiki-ng/contiki-ng.git contiki-ng > clone.log 2>&1
(cd contiki-ng && git checkout -q 735e87c3e5060e9c427b214e55c372967f595c04 && git submodule update --init tools/cooja >> ../clone.log 2>&1 && git -C tools/cooja rev-parse --short HEAD)
(cd contiki-ng/tools/cooja && ./gradlew jar --no-daemon --max-workers=1 \
   -Porg.gradle.java.installations.paths=/usr/lib/jvm/java-25-openjdk-amd64 \
   -Porg.gradle.java.installations.auto-download=false > /home/claude/work/gradle.log 2>&1; echo gradle_exit=$?; ls build/libs)
# ota-tsch-scheduler, branch v10
[ -d /home/claude/aykhan28/ota-tsch-scheduler ] || GIT_LFS_SKIP_SMUDGE=1 git clone --depth 20 -b v10 https://github.com/aykhan28/ota-tsch-scheduler /home/claude/aykhan28/ota-tsch-scheduler
git -C /home/claude/aykhan28/ota-tsch-scheduler log --oneline -1
