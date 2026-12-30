#!/bin/bash
cd "$(dirname "$0")"
[ -x ./flightsim ] || make -j4
exec ./flightsim "$@"
