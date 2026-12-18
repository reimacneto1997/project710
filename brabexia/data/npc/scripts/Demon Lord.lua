-- sven, the bewitched bunny
-- it's a sample script, i dont know lua well enough to
-- make some fancy code
-- the good thing is, that this scripts can easily be developed
-- seperately from the main programm
-- perhaps we should write some docu

-- the id of the creature we are attacking, following, etc.

target = 0
following = false
attacking = false
changetarget = false
delay = 0
saydelay = 0
summon = 0
diagonal = 0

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
					--selfSay('.Stupid ' .. nome .. '!')
				end
			end
		end
	end
	if changetarget then
		attacking = false
		changetarget = false
	elseif math.random(80) == 2 then
		attacking = false
		--selfSay('.Run, ' .. nome .. '!')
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
		attacking = false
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
	--nothing special has happened
	--but perhaps we want to do an action?

	if following == true then
		moveToCreature(target)
		return
	end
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
		if delay == 3 then
			delay = 0
			if summon > 0 then
				summon = summon -1
			end
			if dist<=6 then
				rand = math.random(32)
				if rand >= 1 and rand <= 2 then
					selfSay('exevo gran mas vis')
					if rand == 1 then
						selfSay('demon gran vis lux')
					end
				elseif rand >= 3 and rand <= 10 then
					selfSay('exura')
				elseif (rand >= 11 and rand <= 14) then
					selfSay('demon gran vis lux')
				elseif rand >= 15 and rand <= 17 then
					selfSay('exori')
				elseif rand >= 18 and rand <=19 then
					selfSay('exevo mort hur')
				elseif rand >= 20 and rand <= 21 then
					if summon == 0 then
						selfSay('/s Fire Elemental')
						summon = 5
					end
				elseif rand >= 22 and rand <= 24 then
					selfSay('exori flam hur')
				elseif rand >= 25 and rand <= 28 then
					selfSay('brabexi gfb')
				elseif rand >= 29 and rand <= 30 and dist > 2 then
					selfSay('brabexi fbomb')					
				elseif rand >= 30 and rand <= 32 then
					selfSay('brabexi mana')
				end
			end
		end
		if dist > 1 then
			moveToCreature(target)
		else
			tx,ty,tz = creatureGetPosition(target)
			if tx ~= nil then
				sx, sy, sz = selfGetPosition()
				if ((tx == sx+1 or tx == sx-1) and (ty == sy+1 or ty == sy-1)) then
					if diagonal == 0 then
						diagonal = 1
					else
						diagonal = 0
						nx = 0
						ny = 0
						if ty < sy then
							ny = sy -1
						else
							ny = sy +1
						end
						if tx < sx then
							nx = sx -1
						else
							nx = sx +1
						end
						moveToPosition(sx, ny, sz)
						sx2, sy2, sz2 = selfGetPosition()
						if (sy2 == sy) then
							moveToPosition(nx, sy, sz)
						end
					end
				else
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
		selfSay(';YOU CANNOT DEFEAT ME!')
	elseif rand == 2 then
		selfSay(';I AM THE LORD OF HELL!')
	elseif rand == 3 then
		selfSay(';FEEL THE FLAMES OF HELL!')
	end
end
