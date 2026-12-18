//////////////////////////////////////////////////////////////////////
// OpenTibia - an opensource roleplaying game
//////////////////////////////////////////////////////////////////////
// implementation of tibia v7.0 protocoll
//////////////////////////////////////////////////////////////////////
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program; if not, write to the Free Software Foundation,
// Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
//////////////////////////////////////////////////////////////////////


#include "definitions.h"

#include <string>
#include <iostream>
#include <sstream>
#include <cstring>

#include "protocol70.h"

#include "items.h"

#include "tile.h"
#include "creature.h"
#include "account.h"
#include "player.h"

#include "networkmessage.h"

#include <stdio.h>

#include "luascript.h"

#include "tasks.h"

extern LuaScript g_config;
std::map<long, Creature*> channel;

Protocol70::Protocol70(SOCKET s)
{
  this->s = s;
}


Protocol70::~Protocol70()
{
}


bool Protocol70::ConnectPlayer()
{
	if (player)
	{
		map->loadPlayer(player);
		return map->placeCreature(player);
	}
	else
		return false;
}


void Protocol70::ReceiveLoop()
{
  NetworkMessage msg;

  while (msg.ReadFromSocket(s))
  {
    parsePacket(msg);
  }

  if (s)
    closesocket(s);

  // logout by disconnect?  -> kick
  if (player)
  {
	  map->savePlayer(player);
	  map->removeCreature(player);
  }
}


void Protocol70::parsePacket(NetworkMessage &msg)
{
  uint8_t recvbyte = msg.GetByte();

  if (s && player->health <= 0) {
	 if (recvbyte == 0x14)
		parseLogout(msg);
	     return;
  }

  switch(recvbyte)
  {
    case 0x14: // logout
      parseLogout(msg);
      break;

    case 0x64: // client moving with steps
  	  parseMoveByMouse(msg);
      break;

    case 0x65: // move north
      parseMoveNorth(msg);
      break;

    case 0x66: // move east
      parseMoveEast(msg);
      break;

    case 0x67: // move south
      parseMoveSouth(msg);
      break;

    case 0x68: // move west
      parseMoveWest(msg);
      break;

    case 0x6F: // turn north
      parseTurnNorth(msg);
      break;

    case 0x70: // turn east
      parseTurnEast(msg);
      break;

    case 0x71: // turn south
      parseTurnSouth(msg);
      break;

    case 0x72: // turn west
      parseTurnWest(msg);
      break;

    case 0x78: // throw item
      parseThrow(msg);
      break;
     case 0x82: // use item
      parseUseItem(msg);
      break;
     case 0x83: // use item
      parseUseItemEx(msg);
      break;
	 case 0x84: // use item on battle window
	  break;
     case 0x87: // close container
      parseCloseContainer(msg);
      break;
     case 0x8C: // throw item
      parseLookAt(msg);
      break;
    case 0x96:  // say something
      parseSay(msg);
      break;
    case 0xA1: // attack
      parseAttack(msg);
      break;
    case 0xD2: // request Outfit
      parseRequestOutfit(msg);
      break;
    case 0xD3: // set outfit
      parseSetOutfit(msg);
      break;
    case 0x97: // request Channels
      parseGetChannels(msg);
      break;
    case 0x98: // open Channel
      parseOpenChannel(msg);
      break; 
    case 0x99: // close Channel
      //parseCloseChannel(msg);
      break;
    case 0x9A: // open priv
      parseOpenPriv(msg);
      break;       
    case 0xBE: // cancel move
      parseCancelMove(msg);
      break;
    case 0xA0: // set attack and follow mode
      parseModes(msg);
      break;
    case 0x69: // client quit without logout 
      break;    
	case 0xC9: // ?
	  break;
    default:
         printf("unknown packet header: %x \n", recvbyte);
         parseDebug(msg);
         break;  
  }
				//so we got the action, now we ask the map to execut it
/*  if(action.type!=ACTION_NONE){
  	switch(map->requestAction(player, &action)){
		case TMAP_ERROR_TILE_OCCUPIED:
			sendPlayerSorry(TMAP_ERROR_TILE_OCCUPIED);
		break;
	}
  }
  */
}

/*int Protocol70::doAction(Action* action){
	if(action->type!=ACTION_NONE){
		switch(map->requestAction(player,action)){
			case TMAP_ERROR_TILE_OCCUPIED:
				sendPlayerSorry(TMAP_ERROR_TILE_OCCUPIED);
			break;
		}
	}
	return 0;
}*/


void Protocol70::GetMapDescription(unsigned short x, unsigned short y, unsigned char z,
                                   unsigned short width, unsigned short height,
                                   NetworkMessage &msg)
{
	Tile* tile;

  for (int nx = 0; nx < width; nx++)
    for (int ny = 0; ny < height; ny++)
    {
      tile = map->getTile(x + nx, y + ny, (unsigned char)z);

      if (tile)
      {
				msg.AddItem(&tile->ground);

        int count = 1;

        if (tile->splash)
        {
          msg.AddItem(tile->splash);
          count++;
        }

        ItemVector::iterator it;
		    for (it = tile->topItems.begin(); ((it !=tile->topItems.end()) && (count < 10)); it++)
        {
  			  msg.AddItem(*it);
          count++;
        }

        CreatureVector::iterator itc;
		    for (itc = tile->creatures.begin(); ((itc !=tile->creatures.end()) && (count < 10)); itc++)
        { if (player == (*itc) || (*itc)->invisible == false)
			{
          bool known;
          unsigned long removedKnown;
          checkCreatureAsKnown((*itc)->getID(), known, removedKnown);
  			  msg.AddCreature(*itc, known, removedKnown);
          count++;
			}
        }


		    for (it = tile->downItems.begin(); ((it !=tile->downItems.end()) && (count < 10)); it++)
        {
  			  msg.AddItem(*it);
          count++;
        }
      }
       // tile end
      if ((nx != width-1) || (ny != height-1))
      {
        msg.AddByte(0);
        msg.AddByte(0xFF);
      }
    }
}


void Protocol70::checkCreatureAsKnown(unsigned long id, bool &known, unsigned long &removedKnown)
{
	// loop through the known player and check if the given player is in
  std::list<unsigned long>::iterator i;
  for(i = knownPlayers.begin(); i != knownPlayers.end(); ++i)
  {
	  if((*i) == id)
	  {
      // know... make the creature even more known...
		  knownPlayers.erase(i);
		  knownPlayers.push_back(id);

		  known = true;
      return;
	  }
  }

  // ok, he is unknown...
  known = false;
	
  // ... but not in future
  knownPlayers.push_back(id);

	// to many known players?
  if(knownPlayers.size() > 64)
  {
    // lets try to remove one from the end of the list
    for (int n = 0; n < 64; n++)
    {
      removedKnown = knownPlayers.front();

      Creature *c = map->getCreatureByID(removedKnown);
      if ((!c) || (!CanSee(c->pos.x, c->pos.y)))
        break;

      // this creature we can't remove, still in sight, so back to the end
      knownPlayers.pop_front();
      knownPlayers.push_back(removedKnown);
    }

    // hopefully we found someone to remove :S, we got only 64 tries
    // if not... lets kick some players with debug errors :)
	  knownPlayers.pop_front();
  }
  else
  {
    // we can cache without problems :)
    removedKnown = 0;
  }
}


// Parse methods
void Protocol70::parseLogout(NetworkMessage &msg)
{
    if(player->inFightTicks >=1000 && player-> health >0) {
         sendCancel("You may not logout during or immediately after a fight!");
         return;
     }    
	// we ask the map to remove us
	if (map->removeCreature(player))
	{
		if (player->health <= 0)
			map->savePlayer(player);
		else
			map->unloadPlayer(player);
		closesocket(s);
		player = NULL;
		s = 0;
	}
}

void Protocol70::parseGetChannels(NetworkMessage &msg){
     sendChannels();
}

void Protocol70::parseOpenChannel(NetworkMessage &msg){
     unsigned short channelId = msg.GetU16();
     sendChannel(channelId);
     std::map<long, Creature*>::iterator sit = channel.find(player->getID());
     if( sit == channel.end() ) {
          channel[player->getID()] = player;
         }
}

void Protocol70::parseCloseChannel(NetworkMessage &msg){
     unsigned short channelId = msg.GetU16();
     std::map<long, Creature*>::iterator sit = channel.find(player->getID());
     if( sit != channel.end() ) {
          channel.erase(sit);
         }
}

void Protocol70::parseOpenPriv(NetworkMessage &msg){
     std::string receiver; 
     receiver = msg.GetString();
     Creature* c = map->getCreatureByName(receiver.c_str());
	 if (c) {
		Player* player = dynamic_cast<Player*>(c);
		if(player) 
		sendOpenPriv(receiver);
	 }
}

void Protocol70::sendOpenPriv(std::string &receiver){
     NetworkMessage newmsg; 
     newmsg.AddByte(0xAD); 
     newmsg.AddString(receiver); 
     newmsg.WriteToSocket(s);
}     

void Protocol70::parseCancelMove(NetworkMessage &msg)
{
player->cancelMove = true;
}

void Protocol70::parseModes(NetworkMessage &msg)
{
player->fightMode = msg.GetByte();
player->followMode = msg.GetByte();
}

void Protocol70::parseDebug(NetworkMessage &msg)
{
  int dataLength = msg.getMessageLength()-3;
  if(dataLength!=0){
  printf("data: ");
  int data = msg.GetByte();
  while( dataLength > 0){
  printf("%d ", data);
  if(--dataLength >0)
                  data = msg.GetByte();
  }
  printf("\n");
  }
}

void Protocol70::parseMoveByMouse(NetworkMessage &msg)
{
	if (player->teleporting)
	{
		sendCancelWalk("");
		return;
	}

  // first we get all directions...
  std::list<Direction> path;
  size_t numdirs = msg.GetByte();
  for (size_t i = 0; i < numdirs; ++i) {
          path.push_back((Direction)msg.GetByte());
  }

  if (player->access != 0)
  {
	  std::list<Direction>::iterator dirs;
	  Position pos = player->pos;
	  for(dirs = path.begin(); dirs != path.end(); ++dirs)
	  {
		switch ((*dirs)) {
			case NORTH:
						pos.y--;
						break;
			case EAST:
						pos.x++;
						break;
			case SOUTH:
						pos.y++;
						break;
			case WEST:
						pos.x--;
						break;
		}
	  }
	  sendCancelWalk("");
	  map->teleportCreature(player, pos.x, pos.y, pos.z, true);
	  return;
  }
  // then we schedule the movement...
  // the interval seems to depend on the speed of the char?
  if(player->cancelMove) {
                              player->cancelMove = false;
                              sendCancelWalk("");                 
                         }
  else{     
  map->addEvent(makeTask(0, MovePlayer(player->getID()), path, 400, StopMovePlayer(player->getID())));
 }
}


void Protocol70::parseMoveNorth(NetworkMessage &msg)
{
	if (player->teleporting)
		return;
	//this->sleepTillMove();
  map->thingMove(player, player,
                 player->pos.x, player->pos.y-1, player->pos.z);
}


void Protocol70::parseMoveEast(NetworkMessage &msg)
{
	if (player->teleporting)
		return;
	//this->sleepTillMove();
  map->thingMove(player, player,
                 player->pos.x+1, player->pos.y, player->pos.z);
}


void Protocol70::parseMoveSouth(NetworkMessage &msg)
{
	if (player->teleporting)
		return;
	//this->sleepTillMove();
  map->thingMove(player, player,
                 player->pos.x, player->pos.y+1, player->pos.z);
}


void Protocol70::parseMoveWest(NetworkMessage &msg)
{
	if (player->teleporting)
		return;
	//this->sleepTillMove();
  map->thingMove(player, player,
                 player->pos.x-1, player->pos.y, player->pos.z);
}


void Protocol70::parseTurnNorth(NetworkMessage &msg)
{
	map->creatureTurn(player, NORTH);
}


void Protocol70::parseTurnEast(NetworkMessage &msg)
{
  map->creatureTurn(player, EAST);
}


void Protocol70::parseTurnSouth(NetworkMessage &msg)
{
  map->creatureTurn(player, SOUTH);
}


void Protocol70::parseTurnWest(NetworkMessage &msg)
{
  map->creatureTurn(player, WEST);
  
}


void Protocol70::parseRequestOutfit(NetworkMessage &msg)
{
  msg.Reset();

  msg.AddByte(0xC8);
  msg.AddByte(player->looktype);
  msg.AddByte(player->lookhead);
  msg.AddByte(player->lookbody);
  msg.AddByte(player->looklegs);
  msg.AddByte(player->lookfeet);
  switch (player->sex) {
	  case 0:
		  msg.AddByte(PLAYER_FEMALE_1);
		  msg.AddByte(PLAYER_FEMALE_4);
		  break;
	  case 1:
		  msg.AddByte(PLAYER_MALE_1);
		  msg.AddByte(PLAYER_MALE_4);
		  break;
	  case 2:
		  msg.AddByte(160);
		  msg.AddByte(160);
		  break;
	  default:
		  msg.AddByte(PLAYER_MALE_1);
		  msg.AddByte(PLAYER_MALE_4);
  }


  msg.WriteToSocket(s);
}


void Protocol70::sendSetOutfit(const Creature* creature) {
if (CanSee(creature->pos.x, creature->pos.y)) {
	NetworkMessage newmsg;
	newmsg.AddByte(0x8E);
	newmsg.AddU32(creature->getID());
	newmsg.AddByte(creature->looktype);
	newmsg.AddByte(creature->lookhead);
	newmsg.AddByte(creature->lookbody);
	newmsg.AddByte(creature->looklegs);
	newmsg.AddByte(creature->lookfeet);
	newmsg.WriteToSocket(s);
}
}

void Protocol70::sendChannels(){
     NetworkMessage newmsg;
	 newmsg.AddByte(0xAB);
	 
	 newmsg.AddByte(3); //how many
	 
	 newmsg.AddByte(0xFF); //priv chan
	 newmsg.AddByte(0xFF); //priv chan
	 newmsg.AddString("Private Chat Channel");
	 
	 newmsg.AddByte(0x00); //clan chan
	 newmsg.AddByte(0x00); //clan chan
	 newmsg.AddString("Brabexia Channel");
	 
	 newmsg.AddByte(0x04);
	 newmsg.AddByte(0x00);
	 newmsg.AddString("Game-Chat");
	 newmsg.WriteToSocket(s);
	 
}

void Protocol70::sendChannel(unsigned short channelId){
     NetworkMessage newmsg;
     if(channelId == 4){
	 newmsg.AddByte(0xAC);
	 
	 newmsg.AddU16(channelId);
	 
	 newmsg.AddString("Game-Chat");
	 
	 newmsg.WriteToSocket(s);
     }
	 
}

void Protocol70::sendIcons(int icons){
     NetworkMessage newmsg;
	 newmsg.AddByte(0xA2);
	 newmsg.AddByte(icons);
	 newmsg.WriteToSocket(s);
     }

void Protocol70::parseSetOutfit(NetworkMessage &msg)
{
    int temp = msg.GetByte();
    if ( (player->sex == 0 && temp >= 136 && temp <= 139) || (player->sex == 1 && temp >= 128 && temp <= 131)){ 
	player->looktype= temp;
	player->lookmaster = player->looktype;
	player->lookhead=msg.GetByte();
	player->lookbody=msg.GetByte();
	player->looklegs=msg.GetByte();
	player->lookfeet=msg.GetByte();

	if (player->sex > 1) {
		std::cout << "set outfit to: " << (int)(player->lookhead) << " / " << (int)player->lookbody << " / " << (int)player->looklegs << " / " <<  (int)player->lookfeet << std::endl;
	}
	map->creatureChangeOutfit(player);
    }
}


void Protocol70::parseUseItemEx(NetworkMessage &msg)
{
	unsigned short from_x = msg.GetU16();
	unsigned short from_y = msg.GetU16();
	unsigned char from_z = msg.GetByte();
	unsigned short item = msg.GetU16();
	unsigned char newpos = msg.GetByte();
	unsigned short to_x = msg.GetU16();
	unsigned short to_y = msg.GetU16();
	unsigned char to_z = msg.GetByte();
	unsigned short tile_id = msg.GetU16();
	unsigned char count = msg.GetByte();

	Position pos;
	pos.x = to_x;
	pos.y = to_y;
	pos.z = to_z;

	if(from_x == 0xFFFF) {
        bool decreaseCharge = false;      
		if(from_y & 0x40) {
			 unsigned char containerid = from_y & 0x0F;
  	                         Item* container = player->getContainer(containerid);
  	                         if(!container)
  	                                 return;
  	 
  	                         Item* runeitem = container->getItem(from_z);
  	                         if(!runeitem)
  	                                 return;
			//This should be loaded from somewhere later (lua? or xml perhaps)
			if(item == 1623) {
				MagicEffectRuneClass runeSpell;
				runeSpell.animationEffect = 0;
				runeSpell.damageEffect = NM_ME_MAGIC_ENERGIE;
				runeSpell.animationcolor = MSG_INFO; 
				runeSpell.offensive = false;
				runeSpell.physical = false;
				runeSpell.centerpos = pos;
				runeSpell.minDamage = (int)(((player->level + player->maglevel) * 3) * 1.4);
				runeSpell.maxDamage = (int)(((player->level + player->maglevel) * 3) * 1.6);
				decreaseCharge = map->creatureThrowRune(player, runeSpell); 
			}
		else
			if(item == 1497 && std::abs(player->pos.x-pos.x)<=1 && std::abs(player->pos.y-pos.y)<=1) {
				Tile* t = map->getTile(pos.x, pos.y, pos.z);
				if (t && t->ground.getID() == 386)
					map->dotileTeleportExternal(player, pos.x, pos.y);
			}
			else if(item == 1654) {
				static unsigned char area[14][18] = {
					{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
					{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
					{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
					{0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0},
					{0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0},
					{0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0},
					{0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0},
					{0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0},
					{0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0},
					{0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0},
					{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
					{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
					{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}
				};

				MagicEffectAreaClass fieldRune;
				fieldRune.animationEffect = NM_ANI_FIRE;
				fieldRune.damageEffect = NM_ME_FIRE_AREA;
				fieldRune.areaEffect = NM_ME_FIRE_AREA;
				fieldRune.animationcolor = 0xB4;
				fieldRune.offensive = true;
				fieldRune.physical = false;
				fieldRune.centerpos = pos;
				memcpy(&fieldRune.area, area, sizeof(area));
				fieldRune.direction = 1;
				fieldRune.minDamage = (int)((player->level*2 + player->maglevel*3) * 0.64) / 2;
				fieldRune.maxDamage = (int)((player->level*2 + player->maglevel*3) * 0.70) / 2;
				decreaseCharge = map->creatureThrowRune(player, fieldRune); 
			}
		else
			if(item == 1663) {
				static unsigned char area[14][18] = {
					{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
					{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
					{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
					{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
					{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
					{0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0},
					{0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0},
					{0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0},
					{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
					{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
					{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
					{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
					{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}
				};

				MagicEffectAreaClass runeAreaSpell;
				runeAreaSpell.animationEffect = NM_ANI_FIRE;
				runeAreaSpell.damageEffect = NM_ME_EXPLOSION_DAMAGE;
				runeAreaSpell.areaEffect = NM_ME_EXPLOSION_AREA;
				runeAreaSpell.animationcolor = 0xB4;
				runeAreaSpell.offensive = true;
				runeAreaSpell.physical = true;
				runeAreaSpell.centerpos = pos;
				memcpy(&runeAreaSpell.area, area, sizeof(area));
				runeAreaSpell.direction = 1;
				runeAreaSpell.minDamage = (int)((player->level*2 + player->maglevel*3) * 0.4) / 2;
				runeAreaSpell.maxDamage = (int)((player->level*2 + player->maglevel*3) * 1.2) / 2;
				decreaseCharge = map->creatureThrowRune(player, runeAreaSpell); 
			}
		else
			if(item == 0x0652) {
				MagicEffectRuneClass runeSpell;
				runeSpell.animationEffect = NM_ANI_SUDDENDEATH;
				runeSpell.damageEffect = NM_ME_MORT_AREA;
				runeSpell.animationcolor = 0xB4; 
				runeSpell.offensive = true;
				runeSpell.physical = true;
				runeSpell.centerpos = pos;
				runeSpell.minDamage = (int)((player->level*2 + player->maglevel*3) * 1.4) / 2;
				runeSpell.maxDamage = (int)((player->level*2 + player->maglevel*3) * 1.6) / 2;
				decreaseCharge = map->creatureThrowRune(player, runeSpell); 
			}
			else if(item == 1643) {
				static unsigned char area[14][18] = {
				{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
				{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
				{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
				{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
				{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
				{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
				{0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0},
				{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
				{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
				{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
				{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
				{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
				{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}};

				MagicEffectGroundClass spellGround;
				spellGround.animationEffect = NM_ANI_ENERGY;
				spellGround.offensive = true;
				spellGround.physical = false;
				spellGround.centerpos = pos;
				memcpy(&spellGround.area, area, sizeof(area));
				spellGround.direction = 1;
				spellGround.groundID = 1190;
				decreaseCharge = map->creatureThrowRune(player, spellGround); 
			}
			else if(item == 1655) {
				static unsigned char area[14][18] = {
				{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
				{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
				{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
				{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
				{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
				{0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0},
				{0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0},
				{0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0},
				{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
				{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
				{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
				{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
				{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}};

				MagicEffectGroundClass spellGround;
				spellGround.animationEffect = NM_ANI_FIRE;
				spellGround.animationcolor = 0xB4;
				spellGround.damageEffect = NM_ME_HITBY_FIRE;
				spellGround.areaEffect = NM_ME_FIRE_AREA;
				spellGround.offensive = true;
				spellGround.physical = false;
				spellGround.centerpos = pos;
				memcpy(&spellGround.area, area, sizeof(area));
				spellGround.direction = 1;
				spellGround.groundID = 1185;
				spellGround.minDamage = 20; //Item::items[spellGround.groundID].damage;
				spellGround.maxDamage = 20; //Item::items[spellGround.groundID].damage;

				decreaseCharge = map->creatureThrowRune(player, spellGround);
			}

			if(decreaseCharge) {
				 runeitem->setItemCharge(((int)runeitem->getItemCharge()) - 1 < 0 ? 0 : runeitem->getItemCharge() - 1);

				if(runeitem->getItemCharge() == 0) {
					container->removeItem(runeitem);
					sendContainerUpdated(runeitem, containerid, 0xFF, from_z, 0xFF, true);
				}	
            }	
		}
	}
}

void Protocol70::parseUseItem(NetworkMessage &msg)
{
	//open main backpack
	//FFFF	0300	00	5506	00	00
	//sent:
	//n		bpid	len	backpack						max		cur	
	//00	5506	08	006261636B7061636B	1400	09	5406540654063B08C206DE0661DE066431080C4E08

	//open bag 0, new window
	//FFFF	4000	00	5406	00	01
	//sent:
	//n		bpid	len	backpack						max		cur	
	//01	5406	03	00626167						0801	00
	
	//open bag 1, new window
	//FFFF	4000	01	5406	01	02
	//sent:
	//n		bpid	len	backpack						max		cur	
	//02	5406	03	00626167						0801	00

	//close bag 0
	//8701
	//sent:

	//open bag 0, new window
	//FFFF	4000	00	5406	00	01
	//sent:
	//n		bpid	len	backpack						max		cur	
	//01	5406	03	00626167						0801	00

	//open bag 2, new window
	//FFFF	4000	02	5406	02	03
	//sent:
	//n		bpid	len	backpack						max		cur	
	//03	5406	03	00626167						0801	00
	unsigned short x = msg.GetU16();
	unsigned short y = msg.GetU16();
	unsigned char z = msg.GetByte();
	unsigned short item = msg.GetU16();
	unsigned char un = msg.GetByte();
	unsigned char stack = msg.GetByte();
	
#ifdef __DEBUG__
	std::cout << "parseUseItem: " << "x: " << x << ", y: " << (int)y <<  ", z: " << (int)z << ", item: " << (int)item << ", un: " << (int)un << ", stack: " << (int)stack << std::endl;
#endif

	if (item == 1124)
	{
		if (player->access == 0 && ((abs(x - player->pos.x) > 1) || (abs(y - player->pos.y) > 1)))
		{
			player->sendCancel("Too far away.");
			return;
		}
		map->dotileTeleportExternal(player, x, y);
	}
	else if (item == 1369)
	{
		if (player->access == 0 && ((abs(x - player->pos.x) > 1) || (abs(y - player->pos.y) > 1)))
		{
			player->sendCancel("Too far away.");
			return;
		}
		map->doLever(player, x, y, z, false);
	}
	else if (item == 1370)
	{
		if (player->access == 0 && ((abs(x - player->pos.x) > 1) || (abs(y - player->pos.y) > 1)))
		{
			player->sendCancel("Too far away.");
			return;
		}
		map->doLever(player, x, y, z, true);
	}
	else if (item == 1294 && x == 223 && y == 204 && (player->pos.x >= 221 && player->pos.x <= 224) && player->pos.y == 205)
	{
		NetworkMessage msg;
		if (!player->aquest)
		{
			player->aquest = true;
			delete player->items[SLOT_ARMOR];
			player->items[SLOT_ARMOR] = new Item(1767);
			msg.AddPlayerInventoryItem(player, SLOT_ARMOR);
			msg.AddTextMessage(MSG_INFO, "You have found a Demon Armor.");
		}
		else
			msg.AddTextMessage(MSG_INFO, "You already have an Annihilator Gift.");
		player->sendNetworkMessage(&msg);
		return;
	}
	else if (item == 1294 && x == 225 && y == 204 && (player->pos.x == 224 || player->pos.x == 225) && player->pos.y == 205)
	{
		NetworkMessage msg;
		if (!player->aquest)
		{
			player->aquest = true;
			delete player->items[SLOT_LEFT];
			player->items[SLOT_LEFT] = new Item(1691);
			msg.AddPlayerInventoryItem(player, SLOT_LEFT);
			msg.AddTextMessage(MSG_INFO, "You have found a Magic Sword.");
		}
		else
			msg.AddTextMessage(MSG_INFO, "You already have an Annihilator Gift.");
		player->sendNetworkMessage(&msg);
		return;
	}
	else if (item == 1294 && x == 227 && y == 204  && (player->pos.x == 227 || player->pos.x == 228) && player->pos.y == 205)
	{
		NetworkMessage msg;
		if (!player->aquest)
		{
			player->aquest = true;
			delete player->items[SLOT_LEFT];
			player->items[SLOT_LEFT] = new Item(1722);
			msg.AddPlayerInventoryItem(player, SLOT_LEFT);
			msg.AddTextMessage(MSG_INFO, "You have found a Stonecutter's Axe.");
		}
		else
			msg.AddTextMessage(MSG_INFO, "You already have an Annihilator Gift.");
		player->sendNetworkMessage(&msg);
		return;
	}
	else if (item == 1294 && x == 229 && y == 204 && (player->pos.x >= 228 && player->pos.x <= 230) && player->pos.y == 205)
	{
		NetworkMessage msg;
		if (!player->aquest)
		{
			player->aquest = true;
			player->items[SLOT_BACKPACK]->addItem(new Item(1495));
			msg.AddTextMessage(MSG_INFO, "You have found a Teddy Bear.");
		}
		else
			msg.AddTextMessage(MSG_INFO, "You already have an Annihilator Gift.");
		player->sendNetworkMessage(&msg);
		return;
	}
	else if (item == 1294 && x == 251 && y == 263 && player->pos.x == 252 && player->pos.y == 262)
	{
		NetworkMessage msg;
		if (!player->dquest[0])
		{
			player->dquest[0] = true;
			delete player->items[SLOT_HEAD];
			player->items[SLOT_HEAD] = new Item(1766);
			msg.AddPlayerInventoryItem(player, SLOT_HEAD);
			msg.AddTextMessage(MSG_INFO, "You have found a Demon Helmet.");
		}
		else
			msg.AddTextMessage(MSG_INFO, "You already have a Demon Helmet.");
		player->sendNetworkMessage(&msg);
		return;
	}
	else if (item == 1294 && x == 251 && y == 262 && player->pos.x == 252 && player->pos.y == 262)
	{
		NetworkMessage msg;
		if (!player->dquest[1])
		{
			player->dquest[1] = true;
			delete player->items[SLOT_RIGHT];
			player->items[SLOT_RIGHT] = new Item(1783);
			msg.AddPlayerInventoryItem(player, SLOT_RIGHT);
			msg.AddTextMessage(MSG_INFO, "You have found a Demon Shield.");
		}
		else
			msg.AddTextMessage(MSG_INFO, "You already have a Demon Shield.");
		player->sendNetworkMessage(&msg);
		return;
	}
	else if (item == 1294 && x == 251 && y == 261 && player->pos.x == 252 && player->pos.y == 262)
	{
		NetworkMessage msg;
		if (!player->dquest[2])
		{
			player->dquest[2] = true;
			delete player->items[SLOT_FEET];
			player->items[SLOT_FEET] = new Item(1875);
			msg.AddPlayerInventoryItem(player, SLOT_FEET);
			msg.AddTextMessage(MSG_INFO, "You have found Steel Boots.");
		}
		else
			msg.AddTextMessage(MSG_INFO, "You already have Steel Boots.");
		player->sendNetworkMessage(&msg);
		return;
	}
	else if (item == 1294 && x == 7 && y == 255 && player->pos.x == 8 && (player->pos.y >= 254 && player->pos.y <= 256))
	{
		NetworkMessage msg;
		if (!player->deathquest1)
		{
			player->deathquest1 = true;
			delete player->items[SLOT_LEGS];
			player->items[SLOT_LEGS] = new Item(1768);
			msg.AddPlayerInventoryItem(player, SLOT_LEGS);
			msg.AddTextMessage(MSG_INFO, "You have found Demon Legs.");
		}
		else
			msg.AddTextMessage(MSG_INFO, "The chest is empty.");
		player->sendNetworkMessage(&msg);
		return;
	}
	else if (item == 1294 && x == 107 && y == 255 && player->pos.x == 106 && (player->pos.y >= 254 && player->pos.y <= 256))
	{
		NetworkMessage msg;
		if (!player->deathquest2)
		{
			player->deathquest2 = true;
			delete player->items[SLOT_NECKLACE];
			player->items[SLOT_NECKLACE] = new Item(1527);
			msg.AddPlayerInventoryItem(player, SLOT_NECKLACE);
			msg.AddTextMessage(MSG_INFO, "You have found a Death Talisman.");
		}
		else
			msg.AddTextMessage(MSG_INFO, "The chest is empty.");
		player->sendNetworkMessage(&msg);
		return;
	}
	else if (item == 1294 && x == 19 && y == 105 && player->pos.y == 106 && (player->pos.x >= 18 && player->pos.x <= 20))
	{
		NetworkMessage msg;
		if (!player->deathquest3)
		{
			player->deathquest3 = true;
			delete player->items[SLOT_RIGHT];
			player->items[SLOT_RIGHT] = new Item(1777);
			msg.AddPlayerInventoryItem(player, SLOT_RIGHT);
			msg.AddTextMessage(MSG_INFO, "You have found a Mastermind Shield.");
		}
		else
			msg.AddTextMessage(MSG_INFO, "The chest is empty.");
		player->sendNetworkMessage(&msg);
		return;
	}
	else if (item == 1294 && x == 20 && y == 105 && player->pos.y == 106 && (player->pos.x >= 19 && player->pos.x <= 21))
	{
		NetworkMessage msg;
		if (!player->deathquest4)
		{
			player->deathquest4 = true;
			if (player->voc == 1)
			{
				delete player->items[SLOT_LEFT];
				player->items[SLOT_LEFT] = new Item(1699);
				msg.AddPlayerInventoryItem(player, SLOT_LEFT);
				msg.AddTextMessage(MSG_INFO, "You have found a Warlord Sword.");
			}
			else
			{
				delete player->items[SLOT_HEAD];
				player->items[SLOT_HEAD] = new Item(1769);
				msg.AddPlayerInventoryItem(player, SLOT_HEAD);
				msg.AddTextMessage(MSG_INFO, "You have found a Horned Helmet.");
			}
		}
		else
			msg.AddTextMessage(MSG_INFO, "The chest is empty.");
		player->sendNetworkMessage(&msg);
		return;
	}
	else if (item == 1294 && x == 21 && y == 105 && player->pos.y == 106 && (player->pos.x >= 20 && player->pos.x <= 22))
	{
		NetworkMessage msg;
		if (!player->deathquest5)
		{
			player->deathquest5 = true;
			delete player->items[SLOT_FEET];
			player->items[SLOT_FEET] = new Item(1560);
			player->basespeed = 320;
			map->changeSpeed(player->getID(), player->getNormalSpeed());
			msg.AddPlayerInventoryItem(player, SLOT_FEET);
			msg.AddTextMessage(MSG_INFO, "You have found Boots of Haste.");
		}
		else
			msg.AddTextMessage(MSG_INFO, "The chest is empty.");
		player->sendNetworkMessage(&msg);
		return;
	}
	else 
	if(Item(item).isContainer())
  	         {
		msg.Reset();
		Item *newcontainer = NULL;
		/*
  	                 if(x != 0xFFFF) {
  	                         if(abs(player->pos.x - x) > 1 || abs(player->pos.y - y) > 1)
  	                                 return;
  	 
  	                         Tile *t = map->getTile(x, y, z);
  	 
  	                         if(t)
  	                                 newcontainer = (Item*)t->getThingByStackPos(un);
  	                 }
  	                 */
  	 
  	                 if(x == 0xFFFF) {
  	                         Item *parentcontainer = NULL;

		if(0x40 & y) {
			unsigned char containerid = y & 0x0F;
			 parentcontainer = player->getContainer(containerid);

			if(parentcontainer == NULL || !parentcontainer->isContainer()) {
				return;
			}


			int n = 0;
			for (Item::iterator cit = parentcontainer->getItems(); cit != parentcontainer->getEnd(); cit++) {
				if(n == z) {
					newcontainer = (*cit);
					break;
				}
				else
					n++;
			}
		}
		else
			newcontainer = (Item*)player->items[y];
      }
		if(newcontainer && newcontainer->isContainer()) {
			player->addContainer(stack, newcontainer);

			msg.AddByte(0x6E);
			msg.AddByte(stack);

			msg.AddU16(newcontainer->getID());
			msg.AddString(newcontainer->getName());
			msg.AddU16(newcontainer->getContainerMaxItemCount());
			msg.AddByte(newcontainer->getContainerItemCount());

      Item::iterator cit;
			for (cit = newcontainer->getItems(); cit != newcontainer->getEnd(); cit++) {
				msg.AddU16((*cit)->getID());
				if((*cit)->getItemCountOrSubtype() > 1)
					msg.AddByte((*cit)->getItemCountOrSubtype());
			}
	
			msg.WriteToSocket(s);
		}
	}
}

void Protocol70::parseCloseContainer(NetworkMessage &msg)
{
	unsigned char containerid = msg.GetByte();
	player->closeContainer(containerid);

	msg.Reset();

	msg.AddByte(0x6F);
	msg.AddByte(containerid);

	msg.WriteToSocket(s);
}


/*void Protocol70::parseUseItem(Action* action, NetworkMessage &msg){
	action->type=ACTION_ITEM_USE;
	action->pos1.x=(unsigned char)msg[2]*256+(unsigned char)msg[1];
	action->pos1.y=(unsigned char)msg[4]*256+(unsigned char)msg[3];
	action->pos1.z=(unsigned char)msg[5];
	action->stack=(unsigned char)msg[8];
	action->creature=creature;

}
*/



void Protocol70::parseThrow(NetworkMessage &msg)
{
  unsigned short from_x     = msg.GetU16();
  unsigned short from_y     = msg.GetU16(); 
  unsigned char  from_z     = msg.GetByte();
  unsigned char  duno1 = msg.GetByte(); // item type 2 bytes
  unsigned char  duno2 = msg.GetByte();
  unsigned char  from_stack = msg.GetByte();
  unsigned short to_x       = msg.GetU16();
  unsigned short to_y       = msg.GetU16(); 
  unsigned char  to_z       = msg.GetByte();

	map->thingMove(player, from_x, from_y, from_z, from_stack, to_x, to_y, to_z);
}


void Protocol70::parseLookAt(NetworkMessage &msg){
  Position LookPos = msg.GetPosition();
  unsigned short ItemNum = msg.GetU16();

#ifdef __DEBUG__
  std::cout << "look at: " << LookPos << std::endl;
  std::cout << "itemnum: " << ItemNum << std::endl;
#endif

  NetworkMessage newmsg;
  std::stringstream ss;
  
	if (ItemNum == 99)
	{
	Tile *tile = map->getTile(LookPos.x, LookPos.y, LookPos.z);
	if (tile)
	{
		CreatureVector::iterator cit;
		for (cit = tile->creatures.begin(); cit != tile->creatures.end(); cit++)
		{
			Player* p = dynamic_cast<Player*>((*cit));
			if (p)
			{
				if (p->access == 0)
				{
					std::string voc;
					if (p->voc == 1)
						voc = "knight";
					else if (p->voc == 2)
						voc = "paladin";
					else
						voc = "mage";
					ss << "You see " << (player == p ? "yourself. You are" : p->getName() + ". " + (p->sex==0 ? "She" : "He") + " is") << " a " << voc << " (Level " << p->level << ").";
				}
				else
					ss << "You see " << (player == p ? "yourself. You are" : p->getName() + ". " + (p->sex==0 ? "She" : "He") + " is") << " a Gamemaster.";
			}
			else
				ss << "You see " << (*cit)->getFullName() << ".";
			newmsg.AddTextMessage(MSG_INFO, ss.str().c_str());
			sendNetworkMessage(&newmsg);
			return;
		}
	}
	}

//#ifdef __DEBUG__ 
	/*
  if (player->access != 0)
  {
		ss << "You look at " << LookPos << " and see Item # " << ItemNum << ".";
	  Position middle;
	  newmsg.AddTextMessage(MSG_INFO, ss.str().c_str());
  } */
//#else
  /*
  if(ItemNum == 99) //creature
  {
    Tile* tile = map->getTile(LookPos.x, LookPos.y, LookPos.z);
	if (tile && tile->creatures.size()) {
		Creature* creature = tile->creatures.back();
		if(creature){
			if(player == creature) {}
			//newmsg.AddTextMessage(MSG_INFO, creature->getDescription(true).c_str());
			else
			newmsg.AddTextMessage(MSG_INFO, creature->getDescription().c_str());
		}
	}
  } */
  else if (LookPos.x == 250 && LookPos.y == 222)
	newmsg.AddTextMessage(MSG_INFO, "Please stay on a white tile and pull the lever to start Demon Quest. If it's locked, wait for a Gamemaster to unlock it.");
  else if (LookPos.x == 239 && LookPos.y == 222)
	newmsg.AddTextMessage(MSG_INFO, "Demon Quest. The entrance is located on the end of the east corridor.");
  else if (LookPos.x == 223 && LookPos.y == 219)
	newmsg.AddTextMessage(MSG_INFO, "Welcome to Brabexia Dungeon. Here you find the Annihilator and Demon Quest.");
  else if (LookPos.x == 207 && LookPos.y == 233)
	newmsg.AddTextMessage(MSG_INFO, "The Annihilator. Stay on a white tile and pull the lever to die with your friends. If it's locked, wait for a Gamemaster to unlock it. Spectators go to teleporter.");
  else if (LookPos.x == 204 && LookPos.y == 211)
	newmsg.AddTextMessage(MSG_INFO, "The Annihilator Auditorium. Here you can watch safely your friends dying in the Annihilator.");
  else if (LookPos.x == 173 && LookPos.y == 478)
	newmsg.AddTextMessage(MSG_INFO, "Those books are protected by a misterious force.");
  else if (LookPos.x == 204 && LookPos.y == 177)
	newmsg.AddTextMessage(MSG_INFO, "Brabexia Quest under construction. Sorry for the inconvenience.");
  else if (LookPos.x == 226 && LookPos.y == 205)
	newmsg.AddTextMessage(MSG_INFO, "Open a chest to get your gift. You can choose only one of them!");
  else if (LookPos.x == 122 && LookPos.y == 23)
	newmsg.AddTextMessage(MSG_INFO, "WARNING: You may never return if you enter there.");
  else if (LookPos.x == 33 && LookPos.y == 500)
	newmsg.AddTextMessage(MSG_INFO, "Welcome to Death Fortress. We do not guarantee the integrity of your body.");
  else if (LookPos.x == 32 && LookPos.y == 453)
	newmsg.AddTextMessage(MSG_INFO, "Beware of the beast. Do not turn the light on.");
  else if (LookPos.x == 34 && LookPos.y == 345)
	newmsg.AddTextMessage(MSG_INFO, "Death Corridor. Only one may pass at a time.");
  else if (LookPos.x == 17 && LookPos.y == 205)
	newmsg.AddTextMessage(MSG_INFO, "Room of the Lost Souls. Death has taken their body away.");
  else if (LookPos.x == 33 && LookPos.y == 149)
	newmsg.AddTextMessage(MSG_INFO, "Pull the lever to enter the King Arena. Good luck.");
  else if (LookPos.x == 16 && LookPos.y == 104)
	newmsg.AddTextMessage(MSG_INFO, "You will meet Death again sooner or later.");
  else
	newmsg.AddTextMessage(MSG_INFO, Item(ItemNum).getDescription().c_str());
//#endif
  
  sendNetworkMessage(&newmsg);
}



void Protocol70::parseSay(NetworkMessage &msg)
{
  unsigned char type = msg.GetByte();
  
  std::string receiver;
  unsigned short channelId;
  if (type == 4)
    receiver = msg.GetString();
  if (type == 5)
    channelId = msg.GetU16();
  std::string text = msg.GetString();

  if (player->access != 0 && text[0] == '/')
	  if (map->gamemasterCommand(player, text))
		  return;
  
  if (map->creatureSaySpell(player, text))
	  type = 0x01;

  switch (type)
  {
    case 0x01:
      map->creatureSay(player, type, text);
      break;
    case 0x02:
      map->creatureWhisper(player, text);
      break;

    case 0x03:
      map->creatureYell(player, text);
      break;

    case 0x04:
      map->creatureSpeakTo(player, receiver, text);
      break;
    case 0x05:
      map->creatureToChannel(player, type, text, channelId);
      break;
    case 0x09:
      map->creatureBroadcastMessage(player, text);
      break;
  }

	//we should check if this was a command
  /*
	if(msg[4]=='!'){
		action->type=ACTION_NONE;
		Position mypos=player->pos;
		int id;
		std::string tmpstr, tmpstr2;
		int count;
		unsigned int space;
		Action* a = new Action;
		switch(msg[5]){
		case 'q':
		  exit(0);
		  break;
		case 's':
//		  map->saveMapXml();
		  break;
		case 'd':
		  switch(player->lookdir){
		  case 0:
		    mypos.y-=1;
		    break;
		  case 1:
		    mypos.x+=1;
		    break;
		  case 2:
		    mypos.y+=1;
		    break;
		  case 3:
		    mypos.x-=1;
		    break;
		  }
		  map->removeItem(mypos);
		  break;
		case 'i':
		  switch(player->lookdir){
		  case 0:
		    mypos.y-=1;
		    break;
		  case 1:
		    mypos.x+=1;
		    break;
		  case 2:
		    mypos.y+=1;
		    break;
		  case 3:
		    mypos.x-=1;
		    break;
		  }

		  tmpstr=msg.substr(7,msg.length()-7);
		  space=tmpstr.find(" ", 0);
		  if(space==tmpstr.npos)
		    tmpstr2="0";
		  else
		    tmpstr2=tmpstr.substr(space,tmpstr.length()-space);
#ifdef __DEBUG__
		  std::cout << tmpstr << std::endl;
#endif
		  id=atoi(tmpstr.c_str());
		  count=atoi(tmpstr2.c_str());

		  a->type=ACTION_CREATE_ITEM;
		  a->id=id;
		  a->pos1=mypos;
		  a->count=count;
		  if(map->summonItem(a)==TMAP_ERROR_NO_COUNT)
		    sendPlayerSorry("You need to specify a count when you summon this item!");
		  delete a;
		  break;

		  
	      
		case 'g':
		  switch(player->lookdir){
		  case 0:
		    mypos.y-=1;
		    break;
		  case 1:
		    mypos.x+=1;
		    break;
		  case 2:
		    mypos.y+=1;
		    break;
		  case 3:
		    mypos.x-=1;
		    break;
		  }

		  tmpstr=msg.substr(7,msg.length()-7);
#ifdef __DEBUG__
		  std::cout << tmpstr << std::endl;
#endif
		  id=atoi(tmpstr.c_str());
#ifdef __DEBUG__
		  std::cout << id << std::endl;
#endif
		  map->changeGround(mypos,  id);
		  break;

		}
		return;
	}
	action->type=ACTION_SAY;
	action->playername=player->name;
	msg.erase(0,4);
	action->buffer=msg;
	action->pos1=player->pos;
  */
}

void Protocol70::parseAttack(NetworkMessage &msg)
{
  unsigned long playerid = msg.GetU32();
  player->setAttackedCreature(playerid);
}

/*
void Protocol70::sendAction(Action* action){

	std::string buf = "  ";
	if(action->type==ACTION_ITEM_APPEAR){
		sendPlayerItemAppear(action);
	}
	if(action->type==ACTION_ITEM_DISAPPEAR){
		sendPlayerItemDisappear(action);
	}
	if(action->type==ACTION_ITEM_CHANGE){
		sendPlayerItemChange(action);
	}
	if(action->type==ACTION_GROUND_CHANGE){
		sendPlayerChangeGround(action);
	}
	if(action->type==ACTION_LOOK_AT){
		this->sendPlayerLookAt(action->buffer);
	}
	if(action->type==ACTION_REQUEST_APPEARANCE){
		sendPlayerAppearance(action);
	}
	if(action->type==ACTION_CHANGE_APPEARANCE){
		sendPlayerChangeAppearance(action);
	}
}
*/


/*void Protocol70::sendPlayerItemAppear(Action* action){
	std::string buf = "  ";
	buf+=(char)0x6A;
	ADD2BYTE(buf, action->pos1.x);
	ADD2BYTE(buf, action->pos1.y);
	buf+=(char)action->pos1.z;
	ADD2BYTE(buf, action->id);
	if(action->count!=0)
	buf+=(unsigned char)action->count;
	std::cout << "Count:" << action->count << std::endl;
	buf[0]=(char)(buf.size()-2)%256;
	buf[1]=(char)((buf.size()-2)/256)%256;
//	SendData(psocket,buf);
}
*/

/*
void Protocol70::sendPlayerItemDisappear(Action* action){
	std::string buf = "  ";
	buf+=(char)0x6C;
	ADD2BYTE(buf, action->pos1.x);
	ADD2BYTE(buf, action->pos1.y);
	buf+=(char)action->pos1.z;
	buf+=(char)action->stack;
	buf[0]=(char)(buf.size()-2)%256;
	buf[1]=(char)((buf.size()-2)/256)%256;
//	SendData(psocket,buf);
}
*/

/*
void Protocol70::sendPlayerChangeAppearance(Action* action){
	std::string buf = "  ";
	buf+=(char)0x8E;
	ADD4BYTE(buf, action->creature->getID());
	buf+=action->creature->getLook();
	buf[0]=(char)(buf.size()-2)%256;
	buf[1]=(char)((buf.size()-2)/256)%256;
	SendData(psocket,buf);
}
*/


void Protocol70::sendPlayerLookAt(std::string msg){
/*	std::string buf = "  ";
	buf+=(char)0xB4;
	buf+=(char)0x13;
	ADD2BYTE(buf, msg.size());
	buf+=msg;
	buf[0]=(char)(buf.size()-2)%256;
	buf[1]=(char)((buf.size()-2)/256)%256;*/
//	SendData(psocket,buf);
}


/*void Protocol70::sendPlayerChangeGround(Action* action){
	std::string buf = "  ";
	buf+=(char)0x6B;
	ADD2BYTE(buf, action->pos1.x);
	ADD2BYTE(buf, action->pos1.y);
	buf+=(char)action->pos1.z;
	//this is a stackpos but is fixed as ground is always 0x00
	buf+=(char)0x00;
	ADD2BYTE(buf,action->id);
	buf[0]=(char)(buf.size()-2)%256;
	buf[1]=(char)((buf.size()-2)/256)%256;
//	SendData(psocket,buf);
}

  */

/*
void Protocol70::sendPlayerItemChange(Action* action){
	std::string buf = "  ";
	buf+=(char)(0x6B);
	ADDPOS(buf, action->pos1);
	buf+=(char)action->stack;//stack?
	ADD2BYTE(buf,action->id);
	ADD1BYTE(buf,action->count);
	buf[0]=(char)(buf.size()-2)%256;
	buf[1]=(char)((buf.size()-2)/256)%256;
//	SendData(psocket,buf);
}
*/


bool Protocol70::CanSee(int x, int y) const
{
  if ((x >= player->pos.x - 8) && (x <= player->pos.x + 9) &&
      (y >= player->pos.y - 6) && (y <= player->pos.y + 7))
    return true;

  return false;
}


void Protocol70::sendNetworkMessage(NetworkMessage *msg)
{
  msg->WriteToSocket(s);
}



void Protocol70::sendTileUpdated(const Position *Pos)
{
	//1D00	69	CF81	587C	07	9501C405C405C405C405C405C405780600C405C40500FF
  if (CanSee(Pos->x, Pos->y))
  {
	  NetworkMessage msg;
	  msg.AddByte(0x69);
	  msg.AddPosition(*Pos);

	  GetMapDescription(Pos->x, Pos->y, Pos->z, 1, 1, msg);
    msg.AddByte(0);
    msg.AddByte(0xFF);

	  msg.WriteToSocket(s);
  }
}

void Protocol70::sendContainerUpdated(Item *item, unsigned char from_id, unsigned char to_id,
																			unsigned char from_slot, unsigned char to_slot, bool remove)
{
	NetworkMessage msg;
	if(from_id == to_id) {
		//remove item
		msg.AddByte(0x72);
		msg.AddByte(from_id);
		msg.AddByte(from_slot);

		//add item
		msg.AddByte(0x70);
		msg.AddByte(to_id);
		msg.AddU16(item->getID());
	}
	else if(remove) {
		//remove item
		msg.AddByte(0x72);
		msg.AddByte(from_id);
		msg.AddByte(from_slot);
	}
	else
	{
		//add item
		msg.AddByte(0x70);
		msg.AddByte(to_id);
		msg.AddU16(item->getID());
	}

	msg.WriteToSocket(s);
}

void Protocol70::sendThingMove(const Creature *creature, const Thing *thing, const Position *oldPos, unsigned char oldStackPos)
{
  NetworkMessage msg;

	const Creature* c = dynamic_cast<const Creature*>(thing);
  if (c && (CanSee(oldPos->x, oldPos->y)) && (CanSee(thing->pos.x, thing->pos.y)))
  {
    msg.AddByte(0x6D);
    msg.AddPosition(*oldPos);
    msg.AddByte(oldStackPos);
    msg.AddPosition(thing->pos);
  }
  else
  {
    if (CanSee(oldPos->x, oldPos->y))
    {
      msg.AddByte(0x6C);
      msg.AddPosition(*oldPos);
      msg.AddByte(oldStackPos);
    }

    if (CanSee(thing->pos.x, thing->pos.y))
    {
      msg.AddByte(0x6A);
      msg.AddPosition(thing->pos);
      if (c) {
        bool known;
        unsigned long removedKnown;
        checkCreatureAsKnown(((Creature*)thing)->getID(), known, removedKnown);
  			msg.AddCreature((Creature*)thing, known, removedKnown);
      }
      else
        msg.AddItem((Item*)thing);
    }
  }
	
  if (thing == this->player)
  {
		if (oldPos->y > thing->pos.y)        // north, for old x
    {
      msg.AddByte(0x65);
      GetMapDescription(oldPos->x - 8, thing->pos.y - 6, thing->pos.z, 18, 1, msg);
      msg.AddByte(0x7E);
      msg.AddByte(0xFF);
    }
    else if (oldPos->y < thing->pos.y)   // south, for old x
    {
      msg.AddByte(0x67);
      GetMapDescription(oldPos->x - 8, thing->pos.y + 7, thing->pos.z, 18, 1, msg);
      msg.AddByte(0x7E);
      msg.AddByte(0xFF);;
    }

    if (oldPos->x < thing->pos.x)        // east, [with new y]
    {
      msg.AddByte(0x66);
      GetMapDescription(thing->pos.x + 9, thing->pos.y - 6, thing->pos.z, 1, 14, msg);
      msg.AddByte(0x62);
      msg.AddByte(0xFF);
    }
    else if (oldPos->x > thing->pos.x)   // west, [with new y]
    {
      msg.AddByte(0x68);
      GetMapDescription(thing->pos.x - 8, thing->pos.y - 6, thing->pos.z, 1, 14, msg);
      msg.AddByte(0x62);
      msg.AddByte(0xFF);
    }
  }

  msg.WriteToSocket(s);
}


void Protocol70::sendCreatureAppear(const Creature *creature, bool magicEffect)
{
  NetworkMessage msg;

  if ((creature != player) && CanSee(creature->pos.x, creature->pos.y))
  {
   // msg.AddByte(0xD3);
   // msg.AddU32(creature->getID());

    bool known;
    unsigned long removedKnown;
    checkCreatureAsKnown(creature->getID(), known, removedKnown);

    msg.AddByte(0x6A);
    msg.AddPosition(creature->pos);
  	msg.AddCreature(creature, known, removedKnown);

    // login bubble
	if (magicEffect)
		msg.AddMagicEffect(creature->pos, 0x0A);

    //msg.AddByte(0x8D);
    //msg.AddU32(creature->getID());
    //msg.AddByte(0xFF); // 00
    //msg.AddByte(0xFF);

    msg.WriteToSocket(s);
  }
  else if (creature == player)
  {
	  msg.AddByte(0x0A);
    msg.AddU32(player->getID());

    msg.AddByte(0x32);
    msg.AddByte(0x00);


    msg.AddByte(0x64);
    msg.AddPosition(player->pos);
    GetMapDescription(player->pos.x-8, player->pos.y-6, player->pos.z, 18, 14, msg);

    msg.AddByte(0xFF); msg.AddByte(0xFF); msg.AddByte(0xFF); msg.AddByte(0xFF);
    msg.AddByte(0xFF); msg.AddByte(0xFF); msg.AddByte(0xFF); msg.AddByte(0xFF);
    msg.AddByte(0xFF); msg.AddByte(0xFF); msg.AddByte(0xFF); msg.AddByte(0xFF);

	  msg.AddByte(0xE4); // TODO Light level
	  msg.AddByte(0xFF);

	  if (magicEffect)
		msg.AddMagicEffect(player->pos, 0x0A);

    msg.AddPlayerStats(player);

    msg.AddByte(0x82);
    msg.AddByte(map->mapTime); //LIGHT LEVEL
    msg.AddByte(0xd7);//ight?

    //msg.AddByte(0x8d);//8d
    //msg.AddU32(player->getID());
    //msg.AddByte(0x00);//00
    //msg.AddByte(0xd7);//d7

    msg.AddPlayerSkills(player);

    msg.AddPlayerInventoryItem(player, 1);
    msg.AddPlayerInventoryItem(player, 2);
    msg.AddPlayerInventoryItem(player, 3);
    msg.AddPlayerInventoryItem(player, 4);
    msg.AddPlayerInventoryItem(player, 5);
    msg.AddPlayerInventoryItem(player, 6);
    msg.AddPlayerInventoryItem(player, 7);
    msg.AddPlayerInventoryItem(player, 8);
    msg.AddPlayerInventoryItem(player, 9);
    msg.AddPlayerInventoryItem(player, 10);

	msg.AddTextMessage(MSG_EVENT, g_config.getGlobalString("loginmsg", "Welcome to Brabexia (server.brabexia.com)!").c_str());
	//msg.AddTextMessage(MSG_EVENT, "Welcome to Brabexia (server.brabexia.com)!");
	msg.AddTextMessage(MSG_EVENT, "Running Brabexia 7.1 SE. Visit our website HTTP://WWW.BRABEXIA.COM");
    if (map->serverClosing)
		msg.AddTextMessage((MessageClasses)16, "Server is closing soon, you may find some deadly monsters!");


	  msg.WriteToSocket(s);
  }
}


void Protocol70::sendCreatureDisappear(const Creature *creature, unsigned char stackPos, bool magicEffect)
{
  if ((creature != player) && CanSee(creature->pos.x, creature->pos.y))
  {
    NetworkMessage msg;

	if (magicEffect)
		msg.AddMagicEffect(creature->pos, NM_ME_PUFF);

    msg.AddByte(0x6c);
    msg.AddPosition(creature->pos);
    msg.AddByte(stackPos);

    msg.WriteToSocket(s);
  }
}


void Protocol70::sendCreatureTurn(const Creature *creature, unsigned char stackPos)
{
  if (CanSee(creature->pos.x, creature->pos.y))
  {
    NetworkMessage msg;

    msg.AddByte(0x6B);
    msg.AddPosition(creature->pos);
    msg.AddByte(stackPos); 

    msg.AddByte(0x63);
    msg.AddByte(0x00);
    msg.AddU32(creature->getID());
    msg.AddByte(creature->getDirection());

    msg.WriteToSocket(s);
  }
}


void Protocol70::sendCreatureSay(const Creature *creature, unsigned char type, const std::string &text)
{
  NetworkMessage msg;

  msg.AddCreatureSpeak(creature, type, text, 0);
  
  msg.WriteToSocket(s);
}

void Protocol70::sendToChannel(const Creature * creature, unsigned char type, const std::string &text, unsigned short channelId){
     NetworkMessage msg;

  msg.AddCreatureSpeak(creature, type, text, channelId);
  
  msg.WriteToSocket(s);
     }

void Protocol70::sendCancel(const char *msg)
{
  NetworkMessage netmsg;
  netmsg.AddTextMessage(MSG_SMALLINFO, msg);
  netmsg.WriteToSocket(s);
}

void Protocol70::sendCancelAttacking()
{
  NetworkMessage netmsg;
  netmsg.AddByte(0xa3);
  netmsg.WriteToSocket(s);
}

void Protocol70::sendChangeSpeed(const Creature *creature)
{
  NetworkMessage netmsg;
  netmsg.AddByte(0x8F);
  
  netmsg.AddU32(creature->getID());
  netmsg.AddU16(creature->getSpeed());
  
  netmsg.WriteToSocket(s);
}

void Protocol70::sendCancelWalk(const char *msg)
{
  NetworkMessage netmsg;
  netmsg.AddTextMessage(MSG_SMALLINFO, msg);
  netmsg.AddByte(0xB5);
  netmsg.WriteToSocket(s);
}

void Protocol70::sendTeleport(bool magicEffect)
{
		NetworkMessage msg;
/*
		msg.AddByte(0x0A);
		msg.AddU32(player->getID());

		msg.AddByte(0x32);
		msg.AddByte(0x00);
*/
		msg.AddByte(0x64);
		msg.AddPosition(player->pos);
		GetMapDescription(player->pos.x-8, player->pos.y-6, player->pos.z, 18, 14, msg);

		msg.AddByte(0xFF); msg.AddByte(0xFF); msg.AddByte(0xFF); msg.AddByte(0xFF);
		msg.AddByte(0xFF); msg.AddByte(0xFF); msg.AddByte(0xFF); msg.AddByte(0xFF);
		msg.AddByte(0xFF); msg.AddByte(0xFF); msg.AddByte(0xFF); msg.AddByte(0xFF);

		msg.AddByte(0xE4); // TODO Light level
		msg.AddByte(0xFF);

		if (magicEffect)
			msg.AddMagicEffect(player->pos, 0x0A);

		//msg.AddPlayerStats(player);

		msg.AddByte(0x82);
		msg.AddByte(player->light); //LIGHT LEVEL
		msg.AddByte(0xD7);//ight? D7

		//msg.AddByte(0x8d);//8d
		//msg.AddU32(player->getID());
		//msg.AddByte(0x00);//00
		//msg.AddByte(0xd7);//d7

		//msg.AddPlayerSkills(player);

		//msg.AddPlayerInventoryItem(player, 1);
		//msg.AddPlayerInventoryItem(player, 2);
		//msg.AddPlayerInventoryItem(player, 3);
		//msg.AddPlayerInventoryItem(player, 4);
		//msg.AddPlayerInventoryItem(player, 5);
		//msg.AddPlayerInventoryItem(player, 6);
		//msg.AddPlayerInventoryItem(player, 7);
		//msg.AddPlayerInventoryItem(player, 8);
		//msg.AddPlayerInventoryItem(player, 9);
		//msg.AddPlayerInventoryItem(player, 10);


	// msg.AddTextMessage(MSG_EVENT, g_config.getGlobalString("loginmsg", "Welcome.").c_str());

		msg.WriteToSocket(s);
}

void Protocol70::sendVIP(Creature* c)
{
  NetworkMessage msg;
  msg.AddByte(0xD2);
  msg.AddU32(c->getID());
  msg.AddString(c->getName().c_str());
  msg.AddByte(0x01);
  msg.WriteToSocket(s);
}