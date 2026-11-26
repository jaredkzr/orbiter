#!/bin/sh
# The per-vessel cost of vessel definitions' logic scripts, one process per
# case (Tests/Bench/LogicCost.scn). Run from the build folder:
#   flock <lock> sh ../../Tests/Bench/logic_cost.sh   (or with the full path)
# Results: Testing/logic-cost.txt
SRC=$(cd "$(dirname "$0")/../.." && pwd)
rm -f Testing/logic-cost.txt
for k in ShuttlePBDef VlogicBenchIdle VlogicBench ScriptPB; do
	for n in 1 10 100; do
		LOGIC_COST=$k:$n ORBITER_NO_SAVE=1 ORBITER_DAMAGE=0 ORBITER_LOG=Testing/logs/logic-cost.log \
			./Orbiter --scenariox="$SRC/Tests/Bench/LogicCost.scn" --fixedstep=0.02 > /dev/null 2>&1 || echo "$k:$n failed"
	done
done
cat Testing/logic-cost.txt
