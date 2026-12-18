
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
	if mtype == 3 then
		selfSay(".Silence, or they'll kill us!")
	end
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
			selfSay(".I'm innocent!")
		elseif rand == 20 then
			selfSay(".I love you, Mr. Jingles!")
		elseif rand == 30 then
			selfSay(".GM Rocky is the worst of them.")
		elseif rand == 40 then
			selfSay(".I don't use macros, I just click fast...")
		elseif rand == 50 then
			selfSay(".A Gamemaster killed that guy!")
		elseif rand == 60 then
			selfSay(".The food here is really bad.")
		elseif rand == 70 or rand == 5 then
			selfSay(".Come here, Mr. Jingles!")
		elseif rand == 79 then
			selfSay(".Mr. Jingles is a circus mouse. When I get outta here, he's gonna make me famous.")
		end
	end
end

