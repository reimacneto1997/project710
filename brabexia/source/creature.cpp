

#include "definitions.h"

#include <string>
#include <sstream>

#include "creature.h"
#include "tile.h"

using namespace std;

static unsigned int idcount = 0x4711;


Creature::Creature(const char *name) : access(0)
{
  idcount++;

  id         = idcount;

  direction  = NORTH;

  this->name = name;

  lookhead   = 0;
	lookbody   = 0;
	looklegs   = 0;
	lookfeet   = 0;
	lookmaster = 0;
	looktype   = PLAYER_MALE_1;
	pzLocked = false;
	inFightTicks = 0;
    manaShieldTicks = 0;
    hasteTicks = 0;
	burningTicks = 0;
	poisonTicks = 0;
	energyTicks = 0;
	paralyzeTicks = 0;
	lookcorpse = 2276;

  health     = 1000;//150;
  healthmax  = 1000;//150;
  experience = 0;
  lastmove=0;

  lastDamage = 0;

  attackedCreature = 0;
  speed = 220;
  basespeed = 220;
  totaldamage = 0;
  attackers.reserve(40);
  respawnID = 0;
	 invisible = false;
}


void Creature::drainHealth(int damage)
{
  lastDamage = min(health, damage);

  health -= lastDamage;
}

void Creature::drainMana(int damage)
{
  lastDamage = min(mana, damage);

  mana -= lastDamage;
}

bool Creature::canMovedTo(Tile *tile)
{
  if (tile->creatures.size())
    return false;

  return Thing::canMovedTo(tile);
}

std::string Creature::getDescription(bool self){
    std::stringstream s;
	std::string str;	
	s << "You see a " << name << ".";
	str = s.str();
	return str;
            }
