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
#if defined(WIN32) || defined(__WINDOWS__)
#include <windows.h>
#endif

#include <string>
#include <sstream>
#include <iostream>
#include <algorithm>
#include <cstdio>

#include <libxml/xmlmemory.h>
#include <libxml/parser.h>
#include <libxml/xmlsave.h>

using namespace std;

#include <stdlib.h>

#include "protocol.h"
#include "player.h"
#include "luascript.h"

extern LuaScript g_config;

//static unsigned int pidcount = 0;

Player::Player(const char *name, Protocol *p) : Creature(name)
{
  client     = p;

//  pidcount++;

//  setID(pidcount);

	exhaustedTicks  = 0;
	pzLocked = false;
	inFightTicks = 0;
	looktype   = PLAYER_MALE_1;
	voc        = 0;
  cap        = 300;
  mana       = 0;
  manamax    = 0;
  manaspent  = 0;
  this->name= name;
  sex = 0;
  accountNumber = 0;
  premium = false;
  poisoned = burning = energy = drunk = paralised = false;
  light = 0;
  food       = 0;

  level      = 1;
  experience = 180;

  maglevel   = 20;

  access     = 0;
  cancelMove = false;
  fightMode = followMode = 0;
  dquest[0] = dquest[1] = dquest[2] = aquest = deathquest1=deathquest2=deathquest3=deathquest4=deathquest5= false;
  teleporting = false;

  for(int i = 0; i < 7; i++)
  {
    skills[i][SKILL_LEVEL] = 1;
    skills[i][SKILL_TRIES] = 0;
  }

  //set item pointers to NULL
	for(int i = 0; i < 11; i++)
		items[i] = NULL;

  useCount = 0;
} 


Player::~Player()
{
	//std::cout << "Deleting " << name << "(" << useCount << ")" << std::endl;
	for (int i = 0; i < 11; i++)
		if (items[i])
      delete items[i];

  delete client;
}

std::string Player::getDescription(bool self){
    std::stringstream s;
	std::string str;
    if(self){
    s << "You see yourself."; 
    if(voc > 0)
    s << " You are " << g_config.getGlobalStringField("vocations", voc) << ".";
    }
    else {	
	s << "You see " << name << " (Level " << level <<").";
	if(voc > 0){
	if(sex != 0)
    s << " He";
    else
    s << " She";
    s << " is "<< g_config.getGlobalStringField("vocations", voc) << ".";
    }
    }
	str = s.str();
	return str;
            }

Item* Player::getItem(int pos)
{
	if(pos>0 && pos <11)
		return items[pos];
	return NULL;
}

int Player::getWeaponDamage() const
{
	double damagemax = 0;
  for (int slot = SLOT_RIGHT; slot <= SLOT_LEFT; slot++)
	  if (items[slot])
    {
			if ((items[slot]->isWeapon()))
      {
				// check which kind of skill we use...
				// and calculate the damage dealt
				switch (items[slot]->getWeaponType())
        {
					case SWORD:
						damagemax += 3*skills[SKILL_SWORD][SKILL_LEVEL] + 3*Item::items[items[slot]->getID()].attack;
						break;
					case CLUB:
						damagemax += 3*skills[SKILL_CLUB][SKILL_LEVEL] + 3*Item::items[items[slot]->getID()].attack;
						break;
					case AXE:
						damagemax += 3*skills[SKILL_AXE][SKILL_LEVEL] + 3*Item::items[items[slot]->getID()].attack;
						break;
					case DIST:
						damagemax += 4*skills[SKILL_DIST][SKILL_LEVEL];
						break;
					case MAGIC:
						damagemax += (level*2+maglevel*3);
						break;
			  }
		  }
    }

	// no weapon found -> fist fighting
	if (damagemax == 0)
		damagemax = 2*skills[SKILL_FIST][SKILL_LEVEL] + 5;

	// return it
	return 1+(int)(damagemax-(rand()*damagemax/(RAND_MAX+1.0))/4);//1+(int)(damagemax*rand()/(RAND_MAX+1.0));
}

int Player::getWeaponSkill() const
{
	int skill = 0;
  for (int slot = SLOT_RIGHT; slot <= SLOT_LEFT; slot++)
	  if (items[slot])
    {
			if ((items[slot]->isWeapon()))
      {
				// check which kind of skill we use...
				// and calculate the damage dealt
				switch (items[slot]->getWeaponType())
        {
					case SWORD:
						skill += skills[SKILL_SWORD][SKILL_LEVEL] + Item::items[items[slot]->getID()].attack;
						break;
					case CLUB:
						skill += skills[SKILL_CLUB][SKILL_LEVEL] + Item::items[items[slot]->getID()].attack;
						break;
					case AXE:
						skill += skills[SKILL_AXE][SKILL_LEVEL] + Item::items[items[slot]->getID()].attack;
						break;
					case DIST:
						break;
					case MAGIC:
						break;
			  }
		  }
    }

	// no weapon found -> fist fighting
	if (skill == 0)
		skill = skills[SKILL_FIST][SKILL_LEVEL] + 5;

	// return it
	return skill;//1+(int)(damagemax*rand()/(RAND_MAX+1.0));
}

int Player::getShieldDefense() const
{
	double defensemax = 0;
  for (int slot = SLOT_RIGHT; slot <= SLOT_LEFT; slot++)
	  if (items[slot])
    {
		if ((items[slot]->getWeaponType() == SHIELD))
      {
				// check which kind of skill we use...
				// and calculate the damage dealt
				defensemax = 1.15*skills[SKILL_SHIELD][SKILL_LEVEL] + 1.25*Item::items[items[slot]->getID()].defence;
				//std::cout << "defense max " << defensemax << std::endl;
		  }
    }

	// return it
	return 1+(int)(defensemax-(rand()*defensemax/(RAND_MAX+1.0))/4);//1+(int)(damagemax*rand()/(RAND_MAX+1.0));
}

void Player::speak(const std::string &text)
{
}

void Player::sendIcons()
{
     int icons = 0;
     if(inFightTicks >= 6000 || inFightTicks ==4000 || inFightTicks == 2000){
                     icons |= ICON_SWORDS;
                     }
     if(manaShieldTicks >= 1000){
                     icons |= ICON_MANASHIELD;
                     }
     if(speed > getNormalSpeed()){
                     icons |= ICON_HASTE;
                     }
	 else if (speed < getNormalSpeed()){
		icons |= ICON_PARALIZE;
	 }
     if(burningTicks >= 1000){
                icons |= ICON_BURN;
                }   
     if(poisonTicks >= 1000){
                icons |= ICON_POISON;
                }   
	if(energyTicks >= 1000){
        icons |= ICON_ENERGY;
        }   
     client->sendIcons(icons);             
}

int Player::sendInventory(){
	client->sendInventory();
	return true;
}


int Player::addItem(Item* item, int pos){
#ifdef __DEBUG__
	std::cout << "Should add item at " << pos <<std::endl;
#endif

	if(pos>0 && pos <11)
  {
    if (items[pos])
      delete items[pos];
		items[pos]=item;
  }
	client->sendInventory();
	return true;
}

float Player::getSkillMultiplier(int voc_c, int skill_c) {
      float SkillMultipliers[7][5] = {
                             {1.5, 1.5, 1.5, 1.2, 1.1},     // Fist   //for level advances
                             {2, 2, 1.8, 1.2, 1.1},         // Club
                             {2, 2, 1.8, 1.2, 1.1},         // Sword
                             {2, 2, 1.8, 1.2, 1.1},         // Axe
                             {2, 2, 1.8, 1.4, 1.1},         // Distance
                             {1.5, 1.5, 1.5, 1.1, 1.1},     // Shielding
                             {1.1, 1.1, 1.1, 1.1, 1.1}      // Fishing
      };
      
      return SkillMultipliers[skill_c][voc_c];
}

unsigned int Player::getSkillBase (int skill_c) {
    unsigned short int SkillBases[7] = { 50, 50, 50, 50, 30, 100, 20 };       // follows the order of enum skills_t, for level advances
    return SkillBases[skill_c];
}

unsigned int Player::getReqSkilltries (int skill, int level, int voc) {
    return (int) ( 2*getSkillBase(skill) * pow((float) getSkillMultiplier(voc, skill), (float) ( level - 9) ) );
}

void Player::addSkillTry(int skilltry)
{
int skill = 0;
std::string skillname;
for (int slot = SLOT_RIGHT; slot <= SLOT_LEFT; slot++)
    if (items[slot])
    {
     if (items[slot]->isWeapon())
     {
      switch (items[slot]->getWeaponType())
            {
            case SWORD: skill = 2; skillname = "sword fighting"; break;
            case CLUB: skill = 1; skillname = "club fighting"; break;
            case AXE: skill = 3; skillname = "axe fighting"; break;
            case DIST: skill = 4; skillname = "distance fighting"; break;
			case MAGIC: return; break;
            default: skill = 0; skillname = "fist fighting"; break;
            }
      }
    }

skills[skill][SKILL_TRIES] += skilltry;

//for skill level advances
//int reqTries = (int) ( SkillBases[skill] * pow((float) VocMultipliers[skill][voc], (float) ( skills[skill][SKILL_LEVEL] - 10) ) );

//for debug
// cout << Creature::getName() << ", has the vocation: " << voc << " and is training his " << skillname << "(" << skill << "). Tries: " << skills[skill][SKILL_TRIES] << "(" << getReqSkilltries (skill, (skills[skill][SKILL_LEVEL] + 1), voc) << ")\n";
// cout << "Current skill: " << skills[skill][SKILL_LEVEL] << " Skillbase: " << getSkillBase(skill) << ", SkillMultiplier: " << getSkillMultiplier(voc, skill) << "\n";


//Need skill up?
if (skills[skill][SKILL_TRIES] >= getReqSkilltries (skill, (skills[skill][SKILL_LEVEL] + 1), voc))
{
   skills[skill][SKILL_LEVEL]++;
   skills[skill][SKILL_TRIES] = 0;

   NetworkMessage msg;
   std::stringstream advMsg;
   advMsg << "You advanced in " << skillname << ".";
   msg.AddTextMessage(MSG_ADVANCE, advMsg.str().c_str());
   msg.AddPlayerSkills(this);
   sendNetworkMessage(&msg);
}


}

Item* Player::getContainer(unsigned char containerid)
{
  for(containerLayout::iterator cl = vcontainers.begin(); cl != vcontainers.end(); ++cl)
  {
	  if(cl->first == containerid)
			return cl->second;
	}

	return NULL;
}

unsigned char Player::getContainerID(Item* container)
{
  for(containerLayout::iterator cl = vcontainers.begin(); cl != vcontainers.end(); ++cl)
  {
	  if(cl->second == container)
			return cl->first;
	}

	return 0xFF;
}

void Player::addContainer(unsigned char containerid, Item *container)
{
#ifdef __DEBUG__
	cout << Creature::getName() << ", addContainer: " << (int)containerid << std::endl;
#endif
	if(containerid > 0xF)
		return;

	for(containerLayout::iterator cl = vcontainers.begin(); cl != vcontainers.end(); ++cl) {
		if(cl->first == containerid) {
			cl->second = container;
			return;
		}
	}
	
	//id doesnt exist, create it
	containerItem vItem;
	vItem.first = containerid;
	vItem.second = container;

	vcontainers.push_back(vItem);
}

void Player::closeContainer(unsigned char containerid)
{
  for(containerLayout::iterator cl = vcontainers.begin(); cl != vcontainers.end(); ++cl)
  {
	  if(cl->first == containerid)
	  {
		  vcontainers.erase(cl);
			break;
		}
	}

#ifdef __DEBUG__
	cout << Creature::getName() << ", closeContainer: " << (int)containerid << std::endl;
#endif
}

fight_t Player::getFightType()
{
  for (int slot = SLOT_RIGHT; slot <= SLOT_LEFT; slot++)
  {
    if (items[slot])
    {
			if ((items[slot]->isWeapon())) {
				switch (items[slot]->getWeaponType())
        {
					case DIST:
						return FIGHT_DIST;
					case MAGIC:
						return FIGHT_MAGICDIST;
				}
			}
    }
  }
  return FIGHT_MELEE;
}


bool Player::CanSee(int x, int y)
{
  return client->CanSee(x, y);
}


void Player::sendNetworkMessage(NetworkMessage *msg)
{
  client->sendNetworkMessage(msg);
}

void Player::sendCancel(const char *msg)
{
  client->sendCancel(msg);
}
void Player::sendChangeSpeed(Creature* creature){
     client->sendChangeSpeed(creature);
     }

void Player::sendToChannel(Creature *creature, unsigned char type, const std::string &text, unsigned short channelId){
     client->sendToChannel(creature, type, text, channelId);
     }

void Player::sendCancelAttacking()
{
  attackedCreature = 0;   
  client->sendCancelAttacking();
}

void Player::sendCancelWalk(const char *msg)
{
  client->sendCancelWalk(msg);
}

void Player::onThingMove(const Creature *creature, const Thing *thing, const Position *oldPos, unsigned char oldstackpos)
{
  client->sendThingMove(creature, thing, oldPos, oldstackpos);
}

void Player::setAttackedCreature(unsigned long id){
     attackedCreature = id;
        }

void Player::onCreatureAppear(const Creature *creature, bool magicEffect)
{
  client->sendCreatureAppear(creature, magicEffect);
}


void Player::onCreatureDisappear(const Creature *creature, unsigned char stackPos, bool magicEffect)
{
  client->sendCreatureDisappear(creature, stackPos, magicEffect);
}


void Player::onCreatureTurn(const Creature *creature, unsigned char stackPos)
{
  client->sendCreatureTurn(creature, stackPos);
}


void Player::onCreatureSay(const Creature *creature, unsigned char type, const std::string &text)
{
  client->sendCreatureSay(creature, type, text);
}

void Player::onCreatureChangeOutfit(const Creature* creature) {
		  client->sendSetOutfit(creature);
}

void Player::onThink(){}

void Player::onTileUpdated(const Position *Pos)
{
  client->sendTileUpdated(Pos);
}

void Player::onContainerUpdated(Item *item, unsigned char from_id, unsigned char to_id,
																unsigned char from_slot, unsigned char to_slot, bool remove)
{
	client->sendContainerUpdated(item, from_id, to_id, from_slot, to_slot, remove);
}

unsigned long Player::getIP() const
{
	return client->getIP();
}
void Player::savePlayer(std::string &name)
{
	if (name.empty() || name.find_first_of("/\\") != std::string::npos ||
	    name.find("..") != std::string::npos)
		return;

	const std::string filename = "data/players/" + name + ".xml";
	const std::string temporary = filename + ".tmp";
	xmlDocPtr doc = xmlNewDoc((const xmlChar*)"1.0");
	if (!doc)
		return;

	xmlNodePtr root = xmlNewNode(NULL, (const xmlChar*)"player");
	if (!root) {
		xmlFreeDoc(doc);
		return;
	}
	xmlDocSetRootElement(doc, root);

	const auto set = [](xmlNodePtr node, const char* key, long long value) {
		const std::string text = std::to_string(value);
		xmlSetProp(node, (const xmlChar*)key, (const xmlChar*)text.c_str());
	};
	xmlSetProp(root, (const xmlChar*)"name", (const xmlChar*)name.c_str());
	set(root, "account", accountNumber);
	set(root, "sex", sex);
	set(root, "lookdir", getDirection());
	set(root, "exp", (long long)experience);
	set(root, "voc", voc);
	set(root, "level", level);
	set(root, "maglevel", maglevel);
	set(root, "access", access);
	set(root, "cap", cap);

	const auto addPosition = [&](const char* tag, const Position& position) {
		xmlNodePtr node = xmlNewChild(root, NULL, (const xmlChar*)tag, NULL);
		if (!node)
			return;
		set(node, "x", position.x);
		set(node, "y", position.y);
		set(node, "z", position.z);
	};
	addPosition("spawn", pos);
	addPosition("temple", masterPos);

	xmlNodePtr node = xmlNewChild(root, NULL, (const xmlChar*)"health", NULL);
	if (node) {
		set(node, "now", health);
		set(node, "max", healthmax);
		set(node, "food", food);
	}
	node = xmlNewChild(root, NULL, (const xmlChar*)"mana", NULL);
	if (node) {
		set(node, "now", mana);
		set(node, "max", manamax);
		set(node, "spent", manaspent);
	}
	node = xmlNewChild(root, NULL, (const xmlChar*)"look", NULL);
	if (node) {
		set(node, "type", lookmaster);
		set(node, "head", lookhead);
		set(node, "body", lookbody);
		set(node, "legs", looklegs);
		set(node, "feet", lookfeet);
	}

	xmlNodePtr skillsNode = xmlNewChild(root, NULL, (const xmlChar*)"skills", NULL);
	if (skillsNode) {
		for (int i = 0; i < 7; ++i) {
			xmlNodePtr skill = xmlNewChild(skillsNode, NULL, (const xmlChar*)"skill", NULL);
			if (skill) {
				set(skill, "skillid", i);
				set(skill, "level", skills[i][SKILL_LEVEL]);
				set(skill, "tries", skills[i][SKILL_TRIES]);
			}
		}
	}

	xmlNodePtr inventory = xmlNewChild(root, NULL, (const xmlChar*)"inventory", NULL);
	if (inventory) {
		for (int i = 1; i <= 10; ++i) {
			if (!items[i])
				continue;
			xmlNodePtr slot = xmlNewChild(inventory, NULL, (const xmlChar*)"slot", NULL);
			if (!slot)
				continue;
			set(slot, "slotid", i);
			xmlNodePtr item = items[i]->serialize();
			if (item)
				xmlAddChild(slot, item);
		}
	}

	const int saved = xmlSaveFormatFileEnc(temporary.c_str(), doc, "UTF-8", 1);
	xmlFreeDoc(doc);
	if (saved < 0) {
		std::remove(temporary.c_str());
		std::cerr << "Could not save character " << name << std::endl;
		return;
	}

#if defined(WIN32) || defined(__WINDOWS__)
	if (!MoveFileExA(temporary.c_str(), filename.c_str(),
	                 MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
		std::remove(temporary.c_str());
		std::cerr << "Could not replace character save for " << name << std::endl;
	}
#else
	if (std::rename(temporary.c_str(), filename.c_str()) != 0) {
		std::remove(temporary.c_str());
		std::cerr << "Could not replace character save for " << name << std::endl;
	}
#endif
}
void Player::teleport(bool magicEffect)
{
	client->sendTeleport(magicEffect);
}

void Player::moveSelf(unsigned short to_x, unsigned short to_y, unsigned char to_z)
{
	client->sleepTillMove();
	client->map->thingMoveSelf(this, this, to_x, to_y, to_z);
}

void Player::sendVIP(Creature* c, char online)
{
//	client->sendVIP(c, online);
}