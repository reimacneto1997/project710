
delay = 0
talking = false
talkingto = 0
teleporting = false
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
	if msgcontains(msg, 'hail') and msgcontains(msg, 'queen') then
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
			selfSay(".Congratulations, " .. creatureGetName(cid) .. ", even Death can't stop you. Go to our Treasure Room and take your gift.")
			talking = true
			talkingto = cid
		elseif cid ~= talkingto then
			selfSay(".I'm talking to someone already, " .. creatureGetName(cid) .. ".")
		end
	elseif talking and talkingto == cid then
		wait = 0
		if msgcontains(msg, 'fuck you') then
			selfSay('.DIE CRIMINAL!')
			selfAttackCreature(cid)
			selfSay('brabexi sd')
			selfAttackCreature(0)
		elseif msgcontains(msg, 'bye') or msgcontains(msg, 'goodbye') then
			selfSay(".Bye, " .. creatureGetName(cid) .. ". We'll meet again someday...")
			teleporting = false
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
			selfSay(".Bye. We'll meet again someday...")
			talking = false
			talkingto = 0
		end
	end
end

