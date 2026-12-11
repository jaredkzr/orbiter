-- [basebuilder] Never runs: the save's only ship is left out, and the
-- session ends before the script would start (Scenario.WorldNoShipLeft).
oapi.write_log("WorldNoShipLeftTest: FAIL the session started without a ship")
oapi.exit(1)
