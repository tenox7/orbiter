-- Flies a DeltaGlider with an X-keys XK-12 Joystick in software (Tests/fakejoystick.c)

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

log("=== XK-12 Joystick test ===")
v:set_thrustergrouplevel(THGROUP.MAIN, 0.3)
joy({connected = 1})
joy({x = 1023, y = 512, rz = 200, slider = 128})
check("roll right", level(THGROUP.ATT_BANKRIGHT), 1)
check("yaw right", level(THGROUP.ATT_YAWRIGHT), 0)
check("engine", level(THGROUP.MAIN), 0.3)
joy({x = 512})

log("The twist is the rudder: a push, and the opposite push when it goes back")
function twist(rz)
	local right, left = 0, 0
	state.rz = rz
	joy({})
	for i = 1, 300 do
		right = math.max(right, level(THGROUP.ATT_YAWRIGHT))
		left = math.max(left, level(THGROUP.ATT_YAWLEFT))
		if right + left > 0 and level(THGROUP.ATT_YAWRIGHT) + level(THGROUP.ATT_YAWLEFT) == 0 then break end
		proc.wait_sysdt(0.01)
	end
	return right, left
end
function yawrate() return v:get_angvel().y end
v:set_thrustergrouplevel(THGROUP.MAIN, 0)
local rate0 = yawrate()
local right, left = twist(30) -- past the zero point
check("yaw right", right > 0.5, true)
check("yaw left", left, 0)
check("yaw right after the turn", level(THGROUP.ATT_YAWRIGHT), 0)
local rate1 = yawrate()
right, left = twist(200)
check("yaw right", right, 0)
check("yaw left", left > 0.5, true)
local rate2 = yawrate()
log(string.format("yaw rate %.5f, %.5f, %.5f", rate0, rate1, rate2))
check("ship turned", math.abs(rate1 - rate0) > 0.01, true)
check("ship stopped", math.abs(rate2 - rate0) < 0.25*math.abs(rate1 - rate0), true)
check("engine", level(THGROUP.MAIN), 0)
v:set_thrustergrouplevel(THGROUP.MAIN, 0.75)

log("Keys")
joy({b1 = 1})
check("brake", v:get_wheelbrakelevel(1), 1)
joy({b1 = 0})
check("brake", v:get_wheelbrakelevel(1), 0)
press("b2")
check("RCS mode", v:get_rcsmode(), 2)
press("b2")
joy({b3 = 1, x = 1023})
check("yaw right with shift", level(THGROUP.ATT_YAWRIGHT), 1)
proc.wait_simdt(0.5) -- enough rotation, or the autopilot has already finished at the check
joy({b3 = 0, x = 512})
joy({b4 = 1})
check("kill rotation", v:get_navmode(NAVMODE.KILLROT), true)
joy({b4 = 0})

log("The hat direction that comes with a key does not turn the view")
local dir = oapi.get_cameraglobaldir()
joy({hat = 2})
proc.wait_sysdt(0.3)
joy({hat = 8})
local dir2 = oapi.get_cameraglobaldir()
check("view at rest", dir.x*dir2.x + dir.y*dir2.y + dir.z*dir2.z > 0.99, true)

log("Connect it again")
joy({connected = 0})
joy({connected = 1, rz = 10})
check("engine", level(THGROUP.MAIN), 0.75)
joy({b1 = 1})
check("brake", v:get_wheelbrakelevel(1), 1)

if nfail == 0 then log("=== All tests passed ===") end
oapi.exit(nfail == 0 and 0 or 1)
