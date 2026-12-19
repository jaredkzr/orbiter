-- Camera exposure reference scene 08: the night pad launch (fx_pad_night) - the left MFD's ascent
-- autopilot launches on its L key at 3 s (a player's Shift+L).
proc.wait_simdt(3)
oapi.send_mfdkey(0, OAPI_KEY.L)
