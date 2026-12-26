#!/bin/sh
# Renders every portrait into resources/mics/portraits (needs Blender as a Python module: pip install bpy)
cd "$(dirname "$0")"
for m in reference moonstone carnelian jade hematite onyx citrine topaz beryl zircon slate amber obsidian basalt granite galena graphite; do
  python3 portraits.py $m --s 48 --w 520 --h 720 > /dev/null 2>&1
done
