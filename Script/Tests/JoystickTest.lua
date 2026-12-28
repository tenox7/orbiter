-- Flies a DeltaGlider with the test joystick (Tests/fakejoystick.c)

statefile = os.getenv("ORBITER_FAKEJOYSTICK")
state = {}

if not statefile then
	oapi.write_log("This scenario is part of the automatic tests. It needs Tests/fakejoystick.c")
	return
end

function log(line)
	oapi.write_log(line)
	io.stderr:write(line, "\n") -- tests that run at the same time share Orbiter.log
end

function check(name, value, want, tol)
	local ok
	if type(want) == "number" then
		ok = math.abs(value - want) <= (tol or 0.02)
	else
		ok = value == want
	end
	log((ok and " - passed: " or " - FAILED: ")..name.." = "..tostring(value)..(ok and "" or ", expected "..tostring(want)))
	if not ok then nfail = nfail + 1 end
end

-- change the joystick, then let the simulation see it
function joy(changes)
	for k, v in pairs(changes) do state[k] = v end
	local f = io.open(statefile..".new", "w")
	for k, v in pairs(state) do f:write(k, " ", v, "\n") end
	f:close()
	os.rename(statefile..".new", statefile)
	proc.wait_sysdt(0.15)
	proc.wait_frames(3)
end

function press(button)
	joy({[button] = 1})
	joy({[button] = 0})
end

function level(group) return v:get_thrustergrouplevel(group) end

nfail = 0
v = vessel.get_focusinterface()

log("=== Joystick test ===")
v:set_thrustergrouplevel(THGROUP.MAIN, 0.3)
proc.wait_frames(3)
check("engine without joystick", level(THGROUP.MAIN), 0.3)

log("Connect it during the flight. It has not reported any axis yet")
joy({connected = 1})
check("roll left", level(THGROUP.ATT_BANKLEFT), 0)
check("roll right", level(THGROUP.ATT_BANKRIGHT), 0)
check("pitch up", level(THGROUP.ATT_PITCHUP), 0)
check("engine", level(THGROUP.MAIN), 0.3)

log("Axes")
joy({x = 1023, y = 512, rz = 128})
check("roll right", level(THGROUP.ATT_BANKRIGHT), 1)
check("roll left", level(THGROUP.ATT_BANKLEFT), 0)
joy({x = 0})
check("roll left", level(THGROUP.ATT_BANKLEFT), 1)
joy({x = 512, y = 1023})
check("pitch up", level(THGROUP.ATT_PITCHUP), 1)
joy({y = 0})
check("pitch down", level(THGROUP.ATT_PITCHDOWN), 1)
joy({y = 512, rz = 255})
check("yaw right", level(THGROUP.ATT_YAWRIGHT), 1)
joy({rz = 128})
check("yaw right", level(THGROUP.ATT_YAWRIGHT), 0)

log("Control surfaces")
v:set_adcmode(7)
joy({x = 1023, y = 1023, rz = 255})
proc.wait_simdt(3)
check("elevator", v:get_adclevel(AIRCTRL.ELEVATOR), 1)
check("aileron", v:get_adclevel(AIRCTRL.AILERON), 1)
check("rudder", v:get_adclevel(AIRCTRL.RUDDER), 1)
joy({x = 512, y = 512, rz = 128})

log("Throttle: keeps the engine setting until it is moved")
joy({slider = 128})
check("engine", level(THGROUP.MAIN), 0.3)
joy({slider = 0})
check("engine", level(THGROUP.MAIN), 1)
joy({slider = 255})
check("engine", level(THGROUP.MAIN), 0)
joy({slider = 128})
check("engine", level(THGROUP.MAIN), 0.5)

log("Buttons")
joy({b1 = 1})
check("left brake", v:get_wheelbrakelevel(1), 1)
check("right brake", v:get_wheelbrakelevel(2), 1)
joy({b1 = 0})
check("left brake", v:get_wheelbrakelevel(1), 0)

check("RCS mode", v:get_rcsmode(), 1)
press("b2")
check("RCS mode", v:get_rcsmode(), 2)
joy({b2 = 1})
proc.wait_sysdt(0.3)
check("RCS mode while the button stays down", v:get_rcsmode(), 1)
joy({b2 = 0})

joy({b3 = 1, x = 1023})
check("yaw right with shift", level(THGROUP.ATT_YAWRIGHT), 1)
check("roll right with shift", level(THGROUP.ATT_BANKRIGHT), 0)
joy({b3 = 0, x = 512})

press("b4")
check("kill rotation", v:get_navmode(NAVMODE.KILLROT), true)
press("b4")
check("kill rotation", v:get_navmode(NAVMODE.KILLROT), false)

oapi.set_tacc(10)
local up = v:get_touchdownpoints()
press("b5")
proc.wait_simdt(20)
local down = v:get_touchdownpoints()
check("landing gear moved", up.y ~= down.y, true)
oapi.set_tacc(1)

log("Hat")
local dir = oapi.get_cameraglobaldir()
joy({hat = 2})
proc.wait_sysdt(0.3)
joy({hat = 8})
local dir2 = oapi.get_cameraglobaldir()
check("view turned", dir.x*dir2.x + dir.y*dir2.y + dir.z*dir2.z < 0.99, true)

log("Pull the plug with the stick to one side, then connect it again")
joy({x = 1023})
check("roll right", level(THGROUP.ATT_BANKRIGHT), 1)
joy({connected = 0})
check("roll right", level(THGROUP.ATT_BANKRIGHT), 0)
check("engine", level(THGROUP.MAIN), 0.5)
joy({connected = 1, x = 0})
check("roll left", level(THGROUP.ATT_BANKLEFT), 1)
check("engine", level(THGROUP.MAIN), 0.5)
joy({x = 512})

if nfail == 0 then log("=== All tests passed ===") end
oapi.exit(nfail == 0 and 0 or 1)
