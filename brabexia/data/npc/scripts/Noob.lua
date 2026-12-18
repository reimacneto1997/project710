
delay = 0

function onThingMove(creature, thing, oldpos, oldstackpos)

end


function onCreatureAppear(cid)
      	--nome = creatureGetName(cid) 
	--following = true
	--target = cid
end


function onCreatureDisappear(cid)
	--if cid == target then
	--	selfGotoIdle()
	--end
end


function onCreatureTurn(creature)

end


function onCreatureSay(cid, mtype, msg)
	--msg = string.lower(msg)
	--if string.find(msg, '(%a*)hi(%a*)') then
	--	selfSay('Hello, ' .. creatureGetName(cid) .. '!')
	--end
	--if string.find(msg, '(%a*)follow(%a*)') then
		--following = true
		--target = cid
	--	selfSay('Ok!')
	--end
	--if string.find(msg, '(%a*)attack(%a*)') then
		--attacking = true
		--target = cid
		--selfSay('Ok, I will.')
	--end
	--if string.find(msg, '(%a*)stop(%a*)') then
	--	selfGotoIdle()
	--	selfSay('Ok, I will wait here.')
	--end
end


function onCreatureChangeOutfit(creature)

end


function onThink()
	moveRandom()
	delay = delay + 1
	if delay == 7 then
		delay = 0
		rand = math.random(80)
		if rand == 10 then
			selfSay(".free itams plx")
		elseif rand == 20 then
			selfSay(".utveo lux")
		elseif rand == 30 then
			selfSay(".sell club msg me fast")
		elseif rand == 40 then
			selfSay(".plx plx")
		elseif rand == 50 then
			selfSay(".HAIL GM RICARDOG!")
		elseif rand == 60 then
			selfSay(".mine")
		elseif rand == 70 or rand == 5 then
			selfSay(".HALP ME PK PLX")
		elseif rand == 79 then
			selfSay(".Alex Murphy is evul")
		elseif rand == 35 then
			selfSay("/s Noob")
		end
	end
end

