#!/usr/bin/env python3
# check-series.py CACHE: every kept forecast has its steps (run-tests.sh)
import glob, json, sys
fs = glob.glob(sys.argv[1] + '/forecast-*.json')
sys.exit(0 if fs and all(len(json.load(open(f))['series']) > 50 for f in fs) else 1)
