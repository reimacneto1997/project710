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
diagonal = 0

ax=0
ay=0
az=0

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
	elseif math.random(60) == 2 then
		attacking = false
		selfSay(',Come here, ' .. nome .. '!')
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
	--nome = creatureGetName(cid) 
	--if IsMonster() then
	--	return
	--end
	--attackCreature(cid,nome)
	--msg = string.lower(msg)
	--if string.find(msg, 'hi(%a*)') and nome == 'Beckinha' then
	--	selfSay('.Hello, Beckinha!')
	--elseif string.find(msg, 'stop') and nome == 'Beckinha' and getDistanceToCreature(cid) <= 1 then
	--	selfGotoIdle()
	--	return
	--end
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
			if dist<=6 then
				rand = math.random(37)
				if rand >= 1 and rand <= 15 then
					selfSay('exura vita')
				elseif rand >= 18 and rand <= 19 then
					selfSay('brabexi gran mas mort')
				elseif rand >= 22 and rand <=32 then
					selfSay('brabexi sd')
				elseif rand == 33 then
					--changetarget = true
					cid = creatureGetRandomEnemy(1)
					if cid ~= nil and cid > 0 then
						tx,ty,tz = creatureGetPosition(cid)
						if tx ~= nil then
							changenow = true
							if selfCanMoveTo(tx+1,ty,tz) == 1 then
								selfTeleport(tx+1,ty,tz)
							elseif selfCanMoveTo(tx-1,ty,tz) == 1 then
								selfTeleport(tx-1,ty,tz)
							elseif	selfCanMoveTo(tx,ty+1,tz) == 1 then
								selfTeleport(tx,ty+1,tz)
							elseif selfCanMoveTo(tx,ty-1,tz) == 1 then
								selfTeleport(tx,ty-1,tz)
							else
								changenow = false
							end
							if changenow and target ~= cid then
								nome = creatureGetName(cid)
								target = cid
								selfAttackCreature(cid)
								selfSay(',Hello, ' .. nome .. '!')
							end
						end
					end
				end
			end
		end
		if dist > 1 then
			ax, ay, sz = selfGetPosition()
			moveToCreature(target)
			sx, sy, sz = selfGetPosition()
			if sx ~= nil and ax ~= nil then
				if ax ~= sx or ay ~= sy then
					selfSay('brabexi ffield self')
				end
			end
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
						--selfSay('brabexi ffield self')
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
		selfSay(',Death always returns.')
	elseif rand == 2 then
		selfSay(',Your soul will travel to Hell.')
	elseif rand == 3 then
		selfSay(',Your time has come.')
	end
end
