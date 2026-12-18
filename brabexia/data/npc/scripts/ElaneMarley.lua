
delay = 0
talking = false
talkingto = 0
teleporting = false
wait = 0
destino = 0

function onThingMove(creature, thing, oldpos, oldstackpos)

end


function onCreatureAppear(cid)
      	--nome = creatureGetName(cid) 
	--following = true
	--target = cid
end


function onCreatureDisappear(cid)
	if talking and cid == talkingto then
		talking = false
		talkingto = 0
	end
end


function onCreatureTurn(creature)

end

function msgcontains(txt, str)
	return (string.find(txt, str) and not string.find(txt, '(%w+)' .. str) and not string.find(txt, str .. '(%w+)'))
end

function onCreatureSay(cid, mtype, msg)
	msg = string.lower(msg)
	if msgcontains(msg, 'hi') or msgcontains(msg, 'hello') or msgcontains(msg, 'hiho') then
		if talking == false then
			sx,sy,sz = selfGetPosition()
			tx,ty,tz = creatureGetPosition(cid)
			if tx ~= nil then
				if sy > ty then
					selfTurn('north')
				elseif sy < ty then
					selfTurn('south')
				else
					if sx > tx then
						selfTurn('west')
					else
						selfTurn('east')
					end
				end
			end
			selfSay('.Hiho, ' .. creatureGetName(cid) .. '! I can take you to Brabex Island or Kalt Island.')
			talking = true
			talkingto = cid
		elseif cid ~= talkingto then
			selfSay(".I'm talking to someone already, " .. creatureGetName(cid) .. ".")
		end
	elseif talking and talkingto == cid then
		wait = 0
		if msgcontains(msg, 'yes') then
			if teleporting == true then
				selfSay(".Let's go!")
				if destino == 1 then
					creatureTeleport(cid, 172, 197, 7)
				elseif destino == 2 then
					creatureTeleport(cid, 377, 16, 7)
				end
				talking = false
				teleporting = false
			end
		elseif msgcontains(msg, 'no') then
			if teleporting == true then
				selfSay(".Ok then.")
				teleporting = false
			end
		elseif msgcontains(msg, 'elaine') or msgcontains(msg, 'name') or msgcontains(msg, 'marley') then
			selfSay(".Elaine Marley, that's my name.")
			teleporting = false
		elseif msgcontains(msg, 'job') or msgcontains(msg, 'work') or msgcontains(msg, 'profession') then
			selfSay('.I am the captain of this ship.')
			teleporting = false
		elseif msgcontains(msg, 'help') or msgcontains(msg, 'travel') or msgcontains(msg, 'trip') or msgcontains(msg, 'places') then
			selfSay('.I can take you to Brabex Island or Kalt Island.')
			teleporting = false
		elseif msgcontains(msg, 'heal') then
			selfSay(".I can't heal you, I'm not a nurse.")
			teleporting = false
		elseif msgcontains(msg, 'brabex') then
			selfSay(".Do you want to travel to Brabex Island?")
			teleporting = true
			destino = 1
		elseif msgcontains(msg, 'kalt') then
			selfSay(".Do you want to travel to Kalt Island?")
			teleporting = true
			destino = 2
		elseif msgcontains(msg, 'bye') or msgcontains(msg, 'goodbye') then
			selfSay(".Bye, " .. creatureGetName(cid) .. ".")
			teleporting = false
			talking = false
		elseif msgcontains(msg, 'monkey') then
			selfSay(".I kinda like monkeys.")
			teleporting = false
		end
	end
end


function onCreatureChangeOutfit(creature)

end


function onThink()
	if talking == false then
		--moveRandom()
	else
		wait = wait + 1
		if wait == 100 then
			wait = 0
			selfSay(".Bye.")
			talking = false
			talkingto = 0
		end
	end
end

