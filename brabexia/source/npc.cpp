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


#include "definitions.h"

#include <algorithm>
#include <functional>
#include <string>
#include <sstream>
#include <fstream>
#include <cstring>

#include <libxml/xmlmemory.h>
#include <libxml/parser.h>

#include <boost/config.hpp>
#include <boost/bind.hpp>

#include "npc.h"

#include "tile.h"

//static unsigned int cidcount = 0xFFFF; //0xFFFFFF;

Npc::Npc(const char *name, Map* map) : Creature(name)
{
	this->loaded = false;
	std::string filename = "data/npc/" + std::string(name) + ".xml";
	std::transform(filename.begin(), filename.end(), filename.begin(), tolower);
	xmlDocPtr doc = xmlParseFile(filename.c_str());
	if (doc){
		this->loaded=true;
		xmlNodePtr root, p;
		root = xmlDocGetRootElement(doc);

		if (xmlStrcmp(root->name,(const xmlChar*) "npc")){
		//TODO: use exceptions here
		std::cerr << "Malformed XML" << std::endl;
		}

		p = root->children;

		this->scriptname = (const char*)xmlGetProp(root, (const xmlChar *)"script");

		if ((const char*)xmlGetProp(root, (const xmlChar *)"name")) {
			this->name = (const char*)xmlGetProp(root, (const xmlChar *)"name");
		}
		if ((const char*)xmlGetProp(root, (const xmlChar *)"access")) {
			access = atoi((const char*)xmlGetProp(root, (const xmlChar *)"access"));
		}
		if ((const char*)xmlGetProp(root, (const xmlChar *)"level")) {
			level = atoi((const char*)xmlGetProp(root, (const xmlChar *)"level"));
			//setNormalSpeed();
			speed = 300;
			maglevel = atoi((const char*)xmlGetProp(root, (const xmlChar *)"maglevel"));
		}
		if ((const char*)xmlGetProp(root, (const xmlChar *)"exp")) {
			experience = atoi((const char*)xmlGetProp(root, (const xmlChar *)"exp"));
		}/*
		if ((const char*)xmlGetProp(root, (const xmlChar *)"speed")) {
			speed = atoi((const char*)xmlGetProp(root, (const xmlChar *)"speed"));
		}*/

		while (p)
		{
			const char* str = (char*)p->name;
			if (strcmp(str, "mana") == 0){
				this->mana = atoi((const char*)xmlGetProp(p, (const xmlChar *)"now"));
				this->manamax = atoi((const char*)xmlGetProp(p, (const xmlChar *)"max"));
			}
			if (strcmp(str, "health") == 0){
				this->health = atoi((const char*)xmlGetProp(p, (const xmlChar *)"now"));
				this->healthmax = atoi((const char*)xmlGetProp(p, (const xmlChar *)"max"));
			}
			if (strcmp(str, "look") == 0){
				this->looktype = atoi((const char*)xmlGetProp(p, (const xmlChar *)"type"));
				this->lookmaster = this->looktype;
				this->lookhead = atoi((const char*)xmlGetProp(p, (const xmlChar *)"head"));
				this->lookbody = atoi((const char*)xmlGetProp(p, (const xmlChar *)"body"));
				this->looklegs = atoi((const char*)xmlGetProp(p, (const xmlChar *)"legs"));
				this->lookfeet = atoi((const char*)xmlGetProp(p, (const xmlChar *)"feet"));
				this->lookcorpse = atoi((const char*)xmlGetProp(p, (const xmlChar *)"corpse"));
			}
			if (strcmp(str, "attack") == 0){
				std::string attacktype = (const char*)xmlGetProp(p, (const xmlChar *)"type");
				if(attacktype == "melee")
					this->fighttype = FIGHT_MELEE;
				else if (attacktype == "distance")
				{
                    this->fighttype = FIGHT_DIST;
					this->weaponEffect = NM_ANI_BOLT;
				}
                else
                {
					this->fighttype = FIGHT_MAGICDIST;
					this->weaponEffect = NM_ANI_ENERGY;
				}
				this->damage = atoi((const char*)xmlGetProp(p, (const xmlChar *)"damage"));
			}
			if (strcmp(str, "loot") == 0){
				//TODO implement loot
			}
				
			p = p->next;
		}

		xmlFreeDoc(doc);
	}
	//now try to load the script
	this->script = new NpcScript(this->scriptname, this);
	if(!this->script->isLoaded())
		this->loaded=false;
	this->map=map;
	useCount = 0;
	lastmove = 300;
	if (this->loaded)
	{
//		cidcount++;
//		setID(cidcount);
	}
}


Npc::~Npc()
{
	//std::cout << "Deleting " << name << "(" << useCount << ")" << std::endl;
	delete this->script;
}

std::string Npc::getDescription(bool self){
    std::stringstream s;
	std::string str;	
	s << "You see " << name << ".";
	str = s.str();
	return str;
            }
            
int Npc::getWeaponDamage() const
{
	double damagemax = this->damage;
	// return it
	return 1+(int)(damagemax-(rand()*damagemax/(RAND_MAX+1.0))/4);//1+(int)(damagemax*rand()/(RAND_MAX+1.0));
}


void Npc::onThingMove(const Player *player, const Thing *thing, const Position *oldPos, unsigned char oldstackpos){
	//not yet implemented
}

void Npc::onCreatureAppear(const Creature *creature, bool magicEffect){
	this->script->onCreatureAppear(creature->getID());
}

void Npc::onCreatureDisappear(const Creature *creature, unsigned char stackPos, bool magicEffect){
	this->script->onCreatureDisappear(creature->getID());
}

void Npc::onCreatureTurn(const Creature *creature, unsigned char stackpos){
	//not implemented yet, do we need it?
}

void Npc::changeTarget(){
	this->script->changeTarget();
}

void Npc::setAttackedCreature(unsigned long id){
	this->script->setTarget(id);
}

void Npc::onCreatureSay(const Creature *creature, unsigned char type, const std::string &text){
	if(creature->getID() == this->getID())
		return;
	this->script->onCreatureSay(creature->getID(), type, text);
}

void Npc::onCreatureChangeOutfit(const Creature* creature){
	#ifdef __DEBUG_NPC__
		std::cout << "Npc::onCreatureChangeOutfit" << std::endl;
	#endif
	//we dont care about filthy player changing his ugly clothes
}

void Npc::onThink(){
	this->lastmove -= 300;
	if (this->lastmove < 0)
		this->lastmove = 0;
	this->script->onThink();
}


void Npc::doSay(std::string msg){
	if (msg[0]=='.')
	{
		msg.erase(0,1);
		this->map->creatureSay(this, 1, msg);
	}
	else if (msg[0]==',')
	{
		msg.erase(0,1);
		this->map->creatureSay(this, 13, msg);
	}
	else if (msg[0]==';')
	{
		msg.erase(0,1);
		this->map->creatureSay(this, 14, msg);
	}
	else if (msg[0]=='/')
		this->map->gamemasterCommand(this, msg);
		//this->map->creatureSay(this, 1, msg);
	else
		map->creatureSaySpell(this, msg);  
}

void Npc::doAttack(int id){
	attackedCreature = id;
}

void Npc::doMove(int direction){
	switch(direction){
		case 0:
			this->map->thingMove(this, this,this->pos.x, this->pos.y+1, this->pos.z);
		break;
		case 1:
			this->map->thingMove(this, this,this->pos.x+1, this->pos.y, this->pos.z);
		break;
		case 2:
			this->map->thingMove(this, this,this->pos.x, this->pos.y-1, this->pos.z);
		break;
		case 3:
			this->map->thingMove(this, this,this->pos.x-1, this->pos.y, this->pos.z);
		break;
	}
}

void Npc::doMoveTo(Position target){
	if(route.size() == 0 || route.back() != target || route.front() != this->pos){
		route.clear();
		route = this->map->getPathTo(this->pos, target, this);
	}
	if(route.size()==0){
		route = this->map->getPathTo(this->pos, target, this, true);
		//still no route, means there is none
		if(route.size()==0)
			return;
		else route.pop_front();
	}
	else route.pop_front();
	Position nextStep=route.front();
	route.pop_front();
	int dx = nextStep.x - this->pos.x;
	int dy = nextStep.y - this->pos.y;
	this->map->thingMove(this, this,this->pos.x + dx, this->pos.y + dy, this->pos.z);
}

void Npc::doTurn(Direction dir){
	this->map->creatureTurn(this, dir);
}

void Npc::moveSelf(unsigned short to_x, unsigned short to_y, unsigned char to_z)
{
	map->thingMoveSelf(this, this, to_x, to_y, to_z);
	/*
	int ground =	map->getTile(this->pos.x, this->pos.y, this->pos.z)->ground.getID();
	long long delay;
	
	if (Item::items[ground].speed == 0)
		delay = this->lastmove;
	else
		delay = this->lastmove + 320; //this->getStepDuration(ground); //- 300;
		//delay = ((long long)this->lastmove + (long long)this->getStepDuration(Item::items[ground].speed)) -
		//		((long long)OTSYS_TIME());
	
	if (delay < 0)
		delay = 0;

	this->lastmove = delay; //OTSYS_TIME() + delay;
	std::cout << this->name << " delay: " << delay << std::endl;
	map->addEvent(makeTask(delay, boost::bind(&Map::thingMoveSelf, map, this, this, to_x, to_y, to_z ) ));*/
}


NpcScript::NpcScript(std::string scriptname, Npc* npc){
	this->loaded = false;
	if(scriptname == "")
		return;
	luaState = lua_open();
	luaL_openlibs(luaState);
    luaL_dofile(luaState, "data/npc/scripts/lib/npc.lua");
	
	FILE* in=fopen(scriptname.c_str(), "r");
	if(!in)
		return;
	else
		fclose(in);
	luaL_dofile(luaState, scriptname.c_str());
	this->loaded=true;
	this->npc=npc;
	this->setGlobalPointer("addressOfNpc", npc);
	this->registerFunctions();
}

void NpcScript::onThink(){
	lua_pushstring(luaState, "onThink");
	lua_gettable(luaState, LUA_GLOBALSINDEX);
	lua_call(luaState, 0,0);
}


void NpcScript::onCreatureAppear(int cid){
	if(npc->getID() != cid){
		lua_pushstring(luaState, "onCreatureAppear");
		lua_gettable(luaState, LUA_GLOBALSINDEX);
		lua_pushnumber(luaState, cid);
		lua_call(luaState, 1,0);
	}
}

void NpcScript::onCreatureDisappear(int cid){
	lua_pushstring(luaState, "onCreatureDisappear");
	lua_gettable(luaState, LUA_GLOBALSINDEX);
	lua_pushnumber(luaState, cid);
	lua_call(luaState, 1,0);
}

void NpcScript::onCreatureSay(int cid, unsigned char type, const std::string &text){
	//now we need to call the function
	lua_pushstring(luaState, "onCreatureSay");
	lua_gettable(luaState, LUA_GLOBALSINDEX);
	lua_pushnumber(luaState, cid);
	lua_pushnumber(luaState, type);
	lua_pushstring(luaState, text.c_str());
	lua_call(luaState, 3,0);
}

void NpcScript::changeTarget(){
	//now we need to call the function
	lua_pushstring(luaState, "changeTarget");
	lua_gettable(luaState, LUA_GLOBALSINDEX);
	lua_call(luaState, 0,0);
}

void NpcScript::setTarget(unsigned int cid){
	//now we need to call the function
	lua_pushstring(luaState, "setTarget");
	lua_gettable(luaState, LUA_GLOBALSINDEX);
	lua_pushnumber(luaState, cid);
	lua_call(luaState, 1,0);
}

int NpcScript::registerFunctions(){
	lua_register(luaState, "selfSay", NpcScript::luaActionSay);
	lua_register(luaState, "selfMove", NpcScript::luaActionMove);
	lua_register(luaState, "selfTeleport", NpcScript::luaActionTeleport);
	lua_register(luaState, "selfMoveTo", NpcScript::luaActionMoveTo);
	lua_register(luaState, "selfTurn", NpcScript::luaActionTurn);
	lua_register(luaState, "selfGetPosition", NpcScript::luaSelfGetPos);
	lua_register(luaState, "selfAttackCreature", NpcScript::luaActionAttackCreature);
	lua_register(luaState, "creatureTeleport", NpcScript::luaCreatureTeleport);
	lua_register(luaState, "creatureGetLevel", NpcScript::luaCreatureGetLevel);
	lua_register(luaState, "creatureGetName", NpcScript::luaCreatureGetName);
	lua_register(luaState, "creatureGetName2", NpcScript::luaCreatureGetName2);
	lua_register(luaState, "creatureGetEnemy", NpcScript::luaCreatureGetEnemy);
	lua_register(luaState, "creatureGetRandomEnemy", NpcScript::luaCreatureGetRandomEnemy);
	lua_register(luaState, "creatureGetPosition", NpcScript::luaCreatureGetPos);
	lua_register(luaState, "selfGetPosition", NpcScript::luaSelfGetPos);
	lua_register(luaState, "selfGetName", NpcScript::luaSelfGetName);
	lua_register(luaState, "selfAttackType", NpcScript::luaSelfAttackType);
	lua_register(luaState, "selfCanMoveTo", NpcScript::luaSelfCanMoveTo);
	
	return true;
}

Npc* NpcScript::getNpc(lua_State *L){
	lua_getglobal(L, "addressOfNpc");
	Npc* mynpc = static_cast<Npc*>(lua_touserdata(L, -1));
	lua_pop(L,1);

	if(!mynpc){
		return 0;
	}
	return mynpc;
}

int NpcScript::luaCreatureGetName2(lua_State *L){
	const char* s = lua_tostring(L, -1);
	lua_pop(L,1);
	Npc* mynpc = getNpc(L);
	Creature *c = mynpc->map->getCreatureByName(s);
	
	if(c && c->access == 0) {
		lua_pushnumber(L, c->getID());
	}
	else
		lua_pushnumber(L, 0);

	return 1;
}

int NpcScript::luaCreatureGetName(lua_State *L){
	int id = (int)lua_tonumber(L, -1);
	lua_pop(L,1);
	Npc* mynpc = getNpc(L);
	Creature* creature = mynpc->map->getCreatureByID(id);
	if (creature)
		lua_pushstring(L, creature->getName().c_str());
	return 1;
}

int NpcScript::luaCreatureGetLevel(lua_State *L){
	int id = (int)lua_tonumber(L, -1);
	lua_pop(L,1);
	Npc* mynpc = getNpc(L);
	Creature* creature = mynpc->map->getCreatureByID(id);
	if (creature)
		lua_pushnumber(L, creature->level);
	return 1;
}

int NpcScript::luaCreatureGetEnemy(lua_State *L){
	lua_pop(L,1);
	Npc* mynpc = getNpc(L);
	Creature* creature = mynpc->map->getNewTarget(mynpc);
	if (creature)
		lua_pushnumber(L, creature->getID());
	else
		lua_pushnumber(L, 0);
	return 1;
}

int NpcScript::luaCreatureGetRandomEnemy(lua_State *L){
	int voc = (int)lua_tonumber(L, -1);
	lua_pop(L,1);
	Npc* mynpc = getNpc(L);
	Creature* creature = mynpc->map->getNewRandomTarget(mynpc, voc);
	if (creature)
		lua_pushnumber(L, creature->getID());
	else
		lua_pushnumber(L, 0);
	return 1;
}

int NpcScript::luaCreatureGetPos(lua_State *L){
	int id = (int)lua_tonumber(L, -1);
	lua_pop(L,1);
	Npc* mynpc = getNpc(L);
	Creature* c = mynpc->map->getCreatureByID(id);
	
	if(!c){
		lua_pushnil(L);
		lua_pushnil(L);
		lua_pushnil(L);
	}
	else{
		lua_pushnumber(L, c->pos.x);
		lua_pushnumber(L, c->pos.y);
		lua_pushnumber(L, c->pos.z);
	}
	return 3;
}

int NpcScript::luaSelfGetPos(lua_State *L){
	lua_pop(L,1);
	Npc* mynpc = getNpc(L);
	lua_pushnumber(L, mynpc->pos.x);
	lua_pushnumber(L, mynpc->pos.y);
	lua_pushnumber(L, mynpc->pos.z);
	return 3;
}

int NpcScript::luaSelfGetName(lua_State *L){
	lua_pop(L,1);
	Npc* mynpc = getNpc(L);
	lua_pushstring(L, mynpc->getName().c_str());
	return 1;
}

int NpcScript::luaSelfAttackType(lua_State *L){
	int len = lua_strlen(L, -1);
	std::string attacktype(lua_tostring(L, -1), len);
	lua_pop(L,1);
	Npc* mynpc=getNpc(L);
	if(mynpc)
	{
		if(attacktype == "melee")
			mynpc->fighttype = FIGHT_MELEE;
		else if (attacktype == "distance")
		    mynpc->fighttype = FIGHT_DIST;
		else
		    mynpc->fighttype = FIGHT_MAGICDIST;
	}
	return 0;
}

int NpcScript::luaActionSay(lua_State* L){
	int len = lua_strlen(L, -1);
	std::string msg(lua_tostring(L, -1), len);
	lua_pop(L,1);
	//now, we got the message, we now have to find out
	//what npc this belongs to

	Npc* mynpc=getNpc(L);
	if(mynpc)
		mynpc->doSay(msg);
	return 0;
}

int NpcScript::luaActionMove(lua_State* L){
	int dir=(int)lua_tonumber(L, -1);
	lua_pop(L,1);
	Npc* mynpc=getNpc(L);
	if(mynpc)
		mynpc->doMove(dir);
	return 0;
}

int NpcScript::luaActionMoveTo(lua_State* L){
	Position target;
	target.z=(int)lua_tonumber(L, -1);
	lua_pop(L,1);
	target.y=(int)lua_tonumber(L, -1);
	lua_pop(L,1);
	target.x=(int)lua_tonumber(L, -1);
	lua_pop(L,1);
	Npc* mynpc=getNpc(L);
	if(mynpc)
		mynpc->doMoveTo(target);
	return 0;
}

int NpcScript::luaActionTeleport(lua_State* L){
	Position target;
	target.z=(int)lua_tonumber(L, -1);
	lua_pop(L,1);
	target.y=(int)lua_tonumber(L, -1);
	lua_pop(L,1);
	target.x=(int)lua_tonumber(L, -1);
	lua_pop(L,1);
	Npc* mynpc=getNpc(L);
	if(mynpc)
		mynpc->map->teleportCreature(mynpc, target.x, target.y, target.z, true);
	return 0;
}

int NpcScript::luaActionTurn(lua_State* L){
	int len = lua_strlen(L, -1);
	std::string msg(lua_tostring(L, -1), len);
	lua_pop(L,1);
	Npc* mynpc=getNpc(L);
	if(mynpc)
	{
		Direction dir;
		if (msg == "north")
			dir = NORTH;
		else if (msg == "south")
			dir = SOUTH;
		else if (msg == "west")
			dir = WEST;
		else
			dir = EAST;
		mynpc->doTurn(dir);
	}
	return 0;
}

int NpcScript::luaActionAttackCreature(lua_State *L){
	int id=(int)lua_tonumber(L, -1);
	lua_pop(L,1);
	Npc* mynpc=getNpc(L);
	if(mynpc)
		mynpc->doAttack(id);
	return 0;
}

int NpcScript::luaCreatureTeleport(lua_State *L){
	Position target;
	target.z=(int)lua_tonumber(L, -1);
	lua_pop(L,1);
	target.y=(int)lua_tonumber(L, -1);
	lua_pop(L,1);
	target.x=(int)lua_tonumber(L, -1);
	lua_pop(L,1);
	int id=(int)lua_tonumber(L, -1);
	lua_pop(L,1);
	Npc* mynpc=getNpc(L);
	if(mynpc)
	{
		Creature* creature = mynpc->map->getCreatureByID(id);
		if (creature)
			mynpc->map->teleportCreature(creature, target.x, target.y, target.z, true);
	}
	return 0;
}

int NpcScript::luaSelfCanMoveTo(lua_State *L){
	Position target;
	target.z=(int)lua_tonumber(L, -1);
	lua_pop(L,1);
	target.y=(int)lua_tonumber(L, -1);
	lua_pop(L,1);
	target.x=(int)lua_tonumber(L, -1);
	lua_pop(L,1);

	Npc* mynpc=getNpc(L);
	if(mynpc)
	{
		Tile* tile = mynpc->map->getTile(target.x, target.y, target.z);
		if (tile)
		{
			if (mynpc->canMovedTo(tile))
				lua_pushnumber(L, 1);
			else
				lua_pushnumber(L, 0);
		}
		else
			lua_pushnumber(L, 0);
	}
	else
		lua_pushnumber(L, 0);

	return 1;
}
