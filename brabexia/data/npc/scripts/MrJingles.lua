
delay = 0
target = 0
following = false
cheese = false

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


function onCreatureSay(cid, type, msg)
	if creatureGetName(cid) == 'Delacroix' and msg == 'Come here, Mr. Jingles!' then
		target = cid
		following = true
		cheese = false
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
	if cheese == true then
		if getDistanceToPosition(499,15,7) >= 1 then
			selfMoveTo(499,15,7)
		end
	elseif following == true and target ~= 0 then
		dist = getDistanceToCreature(target)
		if dist ~= nil then
			if dist >= 1 then
				moveToCreature(target)
			else
				following = false
			end
		end
	else
		rand = math.random(70)
		if rand == 1 then
			cheese = true
		else
			moveRandom()
		end
	end
end

