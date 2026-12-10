# [basebuilder] The WStack template world's design snapshot (Tests/Worlds/Templates/WStack):
# the stack test rocket (Tests/Stacks/StackRocket) as StackRocket@00000000000000aa, its first
# stage (a member class, StackRocket/S1) 24 m instead of 18 - a ship made from the snapshot
# is told apart from one made from TestVessels/StackRocket.
# cmake -DSRC=<Tests/Stacks/StackRocket> -DDST=<TestWorlds/WStack/ShipDefs/StackRocket@00000000000000aa> -P StackSnapshot.cmake
file(REMOVE_RECURSE "${DST}")
file(COPY "${SRC}/" DESTINATION "${DST}")
file(READ "${DST}/S1/vessel.def" def)
string(REPLACE "\"size\": 18," "\"size\": 24," changed "${def}")
if(changed STREQUAL def)
	message(FATAL_ERROR "StackSnapshot: no \"size\": 18, in ${DST}/S1/vessel.def")
endif()
file(WRITE "${DST}/S1/vessel.def" "${changed}")
