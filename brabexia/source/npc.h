//////////////////////////////////////////////////////////////////////
// OpenTibia - an opensource roleplaying game
//////////////////////////////////////////////////////////////////////
// 
//////////////////////////////////////////////////////////////////////
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
// 
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program; if not, write to the Free Software Foundation,
// Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
//////////////////////////////////////////////////////////////////////


#ifndef __npc_h_
#define __npc_h_


#include "creature.h"
#include "map.h"
#include "luascript.h"

extern "C"
{
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
}


//////////////////////////////////////////////////////////////////////
// Defines an NPC...
class Npc;
class NpcScript : protected LuaScript{
public:
	NpcScript(std::string name, Npc* npc);
	virtual ~NpcScript(){}
//	virtual void onThingMove(const Player *player, const Thing *thing, const Position *oldPos, unsigned char oldstackpos);
	virtual void onCreatureAppear(int cid);
	virtual void onCreatureDisappear(int cid);
//	virtual void onCreatureTurn(const Creature *creature, unsigned char stackpos);
	virtual void onCreatureSay(int cid, unsigned char type, const std::string &text);
	virtual void onThink();
	void changeTarget();
	void setTarget(unsigned int cid);
//	virtual void onCreatureChangeOutfit(const Creature* creature);
	static Npc* getNpc(lua_State *L);
	static int luaActionSay(lua_State *L);
	static int luaActionMove(lua_State *L);
	static int luaActionMoveTo(lua_State *L);
	static int luaActionTeleport(lua_State *L);
	static int luaActionTurn(lua_State *L);
	static int luaCreatureGetLevel(lua_State *L);
	static int luaCreatureGetName(lua_State *L);
	static int luaCreatureGetName2(lua_State *L);
	static int luaCreatureGetEnemy(lua_State *L);
	static int luaCreatureGetRandomEnemy(lua_State *L);
	static int luaCreatureTeleport(lua_State *L);
	static int luaActionAttackCreature(lua_State *L);
	static int luaCreatureGetPos(lua_State *L);
	static int luaSelfGetPos(lua_State *L);
	static int luaSelfGetName(lua_State *L);
	static int luaSelfAttackType(lua_State *L);
	static int luaSelfCanMoveTo(lua_State *L);

  bool isLoaded(){return loaded;}
protected:
	int registerFunctions();
	Npc* npc;
	bool loaded;
};

class Npc : public Creature
{
public:
  Npc(const char *name, Map* map);
  virtual ~Npc();

  virtual bool isPlayer() const { return false; };
  virtual bool isNPC() const { return true; };

  void speak(const std::string &text){};

  const std::string getFullName() const {return name;} ;
  virtual void moveSelf(unsigned short to_x, unsigned short to_y, unsigned char to_z);


  virtual void setAttackedCreature(unsigned long id);


  fight_t getFightType(){return fighttype;};



	//damage per hit
  int damage;
  virtual int getWeaponDamage() const;
int weaponEffect;
  fight_t fighttype;

	Map* map;

  void doSay(std::string msg);
  void doMove(int dir);
  void doMoveTo(Position pos);
  void doTurn(Direction dir);
  void doAttack(int id);
  bool isLoaded(){return loaded;}

  void    usePlayer() { useCount++; };
  void    releasePlayer() {
	  //std::cout << "Release for " << name << " (" << useCount << ")" << std::endl;
	  map->max_players--; useCount--; /*if (useCount == 0) delete this*/;
  };

protected:
  int useCount;
  virtual void onThingMove(const Player *player, const Thing *thing, const Position *oldPos, unsigned char oldstackpos);
  virtual void onCreatureAppear(const Creature *creature, bool magicEffect);
  virtual void onCreatureDisappear(const Creature *creature, unsigned char stackPos, bool magicEffect);
  virtual void onCreatureTurn(const Creature *creature, unsigned char stackpos);
  virtual void onCreatureSay(const Creature *creature, unsigned char type, const std::string &text);
  virtual void onCreatureChangeOutfit(const Creature* creature);
  virtual void onThink();
  virtual void changeTarget();
//  virtual void setAttackedCreature(unsigned long id);
  virtual std::string getDescription(bool self = false);
  std::string name;
  std::string scriptname;
  NpcScript* script;
  std::list<Position> route;
	bool loaded;
};


#endif // __npc_h_
