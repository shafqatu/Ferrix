#!/usr/bin/env python3
# check-expires.py FORECAST: the answer's Expires was read (the pretend server says 30 minutes)
import json, sys
o = json.load(open(sys.argv[1]))
sys.exit(0 if 1700 < o['expires'] - o['checked'] < 1900 else 1)
