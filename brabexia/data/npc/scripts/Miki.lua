
delay = 0
talking = false
talkingto = 0
pergunta = false
wait = 0
turn = true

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
			lvl = creatureGetLevel(cid)
			if lvl >= 120 then
				selfSay(".Hiho, " .. creatureGetName(cid) .. ". Do you like this game?")
				pergunta = true
			else
				selfSay(".Hiho, " .. creatureGetName(cid) .. ".")
			end
			talking = true
			talkingto = cid
		elseif cid ~= talkingto then
			selfSay(".I'm talking to someone already, " .. creatureGetName(cid) .. ".")
		end
	elseif talking and talkingto == cid then
		wait = 0
		if msgcontains(msg, 'yes') and pergunta == true then
			selfSay(".I know, Brabexia is the best!")
			pergunta = false
		elseif msgcontains(msg, 'no') and pergunta == true then
			selfSay(".So why are you playing this game for so long?")
			pergunta = false
		elseif msgcontains(msg, 'job') then
			selfSay(".I sell breads, but they're not ready yet. Come back later.")
			pergunta = false
		elseif msgcontains(msg, 'bye') or msgcontains(msg, 'goodbye') then
			selfSay(".Goodbye, " .. creatureGetName(cid) .. ".")
			pergunta = false
			talking = false
		end
	end
end


function onCreatureChangeOutfit(creature)

end


function onThink()
	if turn then
		selfTurn('south')
		turn = false
	end
	if talking == false then
		--moveRandom()
	else
		wait = wait + 1
		if wait == 100 then
			wait = 0
			selfSay(".Goodbye.")
			talking = false
			talkingto = 0
		end
	end
end

