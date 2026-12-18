ox = 0
oy = 0
oz = 0
movewait = 0

-- get the distance to a creature
function getDistanceToCreature(id)
	if id == 0 or id == nil then
		return nil
	end
	cx, cy, cz = creatureGetPosition(id)
	if cx == nil then
		return nil
	end
	sx, sy, sz = selfGetPosition()
	return math.max(math.abs(sx-cx), math.abs(sy-cy))	
end

function getDistanceToPosition(x,y,z)
	sx, sy, sz = selfGetPosition()
	return math.max(math.abs(sx-x), math.abs(sy-y))	
end

-- do one step to reach position
function moveToPosition(x,y,z)
	selfMoveTo(x, y, z)
end

-- do one step to reach creature
function moveToCreature(id)
	if id == 0 or id == nil then
		selfGotoIdle()
		return
	end
	tx,ty,tz=creatureGetPosition(id)
	if tx == nil then
		selfGotoIdle()
	else
		moveToPosition(tx, ty, tz)
		sx, sy, sz = selfGetPosition()
		if sx == ox and sy == oy then
			if sy > ty and (math.abs(sx-tx) <= math.abs(sy-ty)) then
				selfTurn('north')
			elseif sy < ty and (math.abs(sx-tx) <= math.abs(sy-ty)) then
				selfTurn('south')
			else
				if sx > tx then
					selfTurn('west')
				else
					selfTurn('east')
				end
			end
		else
			ox = sx
			oy = sy
		end
	end
end

function selfGotoIdle()
	following = false
	attacking = false
	changetarget = false
	selfAttackCreature(0)
	target = 0
end

function IsMonster()
	return (nome == 'Demon' or nome == 'Djinn' or nome == 'Dragon Lord' or nome == 'Giant Spider' or nome == 'Necromancer' or nome == 'Behemoth' or nome == 'Fire Elemental' or nome == 'Orc Shaman' or nome == 'Snake' or nome == 'Minotaur Archer' or nome == 'Slime' or nome == 'Orc Berserker'
	or nome == 'Cyclops' or nome == 'Minotaur Mage' or nome == 'Black Knight' or nome == 'Death' or nome == 'Demon Lord' or nome == 'Bug' or nome == 'Skeleton' or nome == 'Beholder' or nome == 'Dragon' or nome == 'Hero' or nome == 'Vampire' or nome == 'Monk' or nome == 'Dwarf Soldier'
	or nome == 'Ghoul' or nome == 'Demon Skeleton' or nome == 'Priestess' or nome == 'Mummy' or nome == 'Death Sniper' or nome == 'Death')
end

function moveRandom()
	movewait = movewait + 1
	if movewait == 6 then
		movewait = 0
		sx, sy, sz = selfGetPosition()
		rand = math.random(4)
		--selfMove(rand-1)
		if rand == 1 and selfCanMoveTo(sx-1, sy, sz) == 1 then
			selfMove(3)
		elseif rand == 2 and selfCanMoveTo(sx+1, sy, sz) == 1 then
			selfMove(1)
		elseif rand == 3 and selfCanMoveTo(sx, sy-1, sz) == 1 then
			selfMove(2)
		elseif selfCanMoveTo(sx, sy+1, sz) == 1 then
			selfMove(0)
		end
	end
end

function changeTarget()
	changetarget = true
end

function setTarget(cid)
	if cid ~= 0 then
		attacking = true
		target = cid
	end
end
