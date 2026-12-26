#!/bin/bash
# Automatic hardware report: four discovery levels, validation against the schema, privacy check.
set -eu
R=$PWD/results/LAB-DBG-12; mkdir -p "$R"; cd tools/multimedia-diagnostics
python3 -m mmdiag standard -f all -o "$R" || [ $? = 1 ]
jq -r '.levels | to_entries[] | "\(.key): \(.value | length) items"' "$R/mmdiag.json"
jq -r '.findings[] | "\(.severity)\t\(.evidence)"' "$R/mmdiag.json" | head -8
python3 -c "import json,jsonschema,sys; jsonschema.validate(json.load(open(sys.argv[1])), json.load(open('schemas/report.schema.json'))); print('schema: valid')" "$R/mmdiag.json"
! grep -iE "$(hostname)|([0-9a-f]{2}:){5}[0-9a-f]{2}" "$R/mmdiag.json" && echo "privacy: no host name, no MAC address"
