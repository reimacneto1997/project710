
delay = 0
talking = false
talkingto = 0
teleporting = false
wait = 0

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
			selfSay('.Hello, ' .. creatureGetName(cid) .. '!')
			talking = true
			talkingto = cid
		elseif cid ~= talkingto then
			selfSay(".I'm talking to someone already, " .. creatureGetName(cid) .. ".")
		end
	elseif talking and talkingto == cid then
		wait = 0
		if msgcontains(msg, 'yes') then
			if teleporting == true then
				selfSay(".Yes sir, boss. I hope I've helped you.")
				creatureTeleport(cid, 35, 268, 7)
				talking = false
				teleporting = false
			end
		elseif msgcontains(msg, 'no') then
			if teleporting == true then
				selfSay(".Right. But I just want to help.")
				teleporting = false
			end
		elseif msgcontains(msg, 'john coffey') or msgcontains(msg, 'name') then
			selfSay('.Yes sir, boss. John Coffey, like the drink, only not spelled the same.')
			teleporting = false
		elseif msgcontains(msg, 'job') or msgcontains(msg, 'work') or msgcontains(msg, 'profession') then
			selfSay('.My job is just to help.')
			teleporting = false
		elseif msgcontains(msg, 'help') then
			selfSay('.I want to help. I can heal you and teleport you to a better place.')
			teleporting = false
		elseif msgcontains(msg, 'heal') then
			selfSay('exura gran mas res')
			selfSay(".Ok. I helped you, didn't I?")
			teleporting = false
		elseif msgcontains(msg, 'teleport') then
			selfSay(".Do you want to be teleported to a better place?")
			teleporting = true
		elseif msgcontains(msg, 'bye') or msgcontains(msg, 'goodbye') then
			selfSay(".Bye, " .. creatureGetName(cid) .. ". Ask me when you need help.")
			teleporting = false
			talking = false
		elseif msgcontains(msg, 'death storm') then
			selfSay(".I didn't steal it, I did what that Djinn asked for. I just wanted to help him.")
			teleporting = false
		elseif msgcontains(msg, 'death king') then
			selfSay(".Death King trapped me here. He thinks I stole something, but I was just helping.")
			teleporting = false
		elseif msgcontains(msg, 'death') then
			selfSay(".Deaths are bad. They hurt me.")
			teleporting = false
		elseif msgcontains(msg, 'treasure') then
			selfSay(".The King has a treasure room, but I've never seen it.")
			teleporting = false
		elseif msgcontains(msg, 'green mile') then
			selfSay(".Some people call the Death Corridor as the Green Mile, but I don't know why.")
			teleporting = false
		end
	end
end


function onCreatureChangeOutfit(creature)

end


function onThink()
	if talking == false then
		moveRandom()
	else
		wait = wait + 1
		if wait == 100 then
			wait = 0
			selfSay(".Bye. Ask me when you need help.")
			talking = false
			talkingto = 0
		end
	end
end

