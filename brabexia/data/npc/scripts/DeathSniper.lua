
target = 0
following = false
attacking = false
changetarget = false
delay = 0
saydelay = 0

function attackCreature(cid, nome)
	if cid == target then
		attacking = true
		return
	else
		dist = getDistanceToCreature(cid)
		if dist ~= nil then
			dist2 = getDistanceToCreature(target)
			if dist2 ~= nil then
				if dist2 > dist then
					changetarget = true
				end
			end
		end
	end
	if changetarget then
		attacking = false
		changetarget = false
	elseif math.random(80) == 2 then
		attacking = false
	end
	if attacking == false then
		attacking = true
		target = cid
	end
end

function onThingMove(creature, thing, oldpos, oldstackpos)

end


function onCreatureAppear(cid)
--	nome = creatureGetName(cid) 
--	if IsMonster() then
--		return
--	end
--	attackCreature(cid,nome)
end


function onCreatureDisappear(cid)
	if cid == target then
		selfGotoIdle()
	end
end


function onCreatureTurn(creature)

end


function onCreatureSay(cid, type, msg)
	--msg = string.lower(msg)
	--if string.find(msg, '(%a*)hi(%a*)') then
	--	selfSay('Hello, ' .. creatureGetName(cid) .. '!')
	--end
	--if string.find(msg, '(%a*)follow(%a*)') then
	--	following = true
	--	target = cid
	--	selfSay('Ok!')
	--end
	--if string.find(msg, '(%a*)attack(%a*)') then
	nome = creatureGetName(cid) 
	if IsMonster() then
		return
	end
	msg = string.lower(msg)
	if string.find(msg, 'hi(%a*)') and nome == 'Beckinha' then
		selfSay('.Hello, Beckinha!')
	elseif string.find(msg, 'stop') and nome == 'Beckinha' and getDistanceToCreature(cid) <= 1 then
		selfGotoIdle()
		return
	end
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
	if attacking == true then
		dist = getDistanceToCreature(target)
		if dist == nil then
			attacking = false
			selfGotoIdle()
			return
		end
		if dist >= 6 then
			changetarget = true
		end
		selfAttackCreature(target)
		delay = delay + 1
		if delay == 2 then
			delay = 0
			if dist<=6 then
				rand = math.random(3)
				if rand == 2 then
					selfSay('brabexi sd')
				elseif rand == 3 then
					selfSay('exura vita')
				end
			end
		end
		tx,ty,tz = creatureGetPosition(target)
		if tx ~= nil then
			sx, sy, sz = selfGetPosition()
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
	end
	if attacking == false or changetarget == true then
		cid = creatureGetEnemy()
		if cid ~= nil and cid > 0 then
			nome = creatureGetName(cid)
			attackCreature(cid,nome)
		end
	end
	saydelay = saydelay + 1
	if saydelay == 5 then
		saydelay = 0
		sayWords()
	end
end

function sayWords()
	rand = math.random(25)
	if rand == 1 then
		selfSay(',Shoot on the intruder!')
	elseif rand == 2 then
		selfSay(',You will not pass!')
	elseif rand == 3 then
		selfSay(',Bring more SDs!')
	end
end
