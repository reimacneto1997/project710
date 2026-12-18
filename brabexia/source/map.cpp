//////////////////////////////////////////////////////////////////////
// OpenTibia - an opensource roleplaying game
//////////////////////////////////////////////////////////////////////
// the map of OpenTibia
//////////////////////////////////////////////////////////////////////
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundumpion; either version 2
// of the License, or (at your option) any later version.
// 
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program; if not, write to the Free Software Foundumpion,
// Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
//////////////////////////////////////////////////////////////////////


#include "definitions.h"

#include <string>
#include <sstream>

#include <map>
#include <algorithm>
#include <cstring>

#include <boost/config.hpp>
#include <boost/bind.hpp>

using namespace std;

#include "otsystem.h"
#include <stdio.h>

#include "items.h"
#include "map.h"
#include "tile.h"

#include "player.h"
#include "tools.h"

#include "networkmessage.h"

#include "npc.h"
#include "spells.h"

#include "luascript.h"
#include <ctype.h>

#define EVENT_CHECKPLAYER          123
#define EVENT_CHECKPLAYERATTACKING 124

extern LuaScript g_config;
extern Spells spells;
extern std::map<long, Creature*> channel;

static std::map<int, AccData> SavedAccs;

Map::Map()
{
	//first we fill the map with
  for(int y = 0; y < MAP_HEIGHT; y++)
  {
    for(int x = 0; x < MAP_WIDTH; x++)
    {
      //				setTile(x,y,7,102);
    }
  }


  OTSYS_THREAD_LOCKVARINIT(mapLock);
  OTSYS_THREAD_LOCKVARINIT(eventLock);
  OTSYS_THREAD_SIGNALVARINIT(eventSignal);

  OTSYS_CREATE_THREAD(eventThread, this);

  dquest[0]=false;
  serverClosing = false;
  respawnEnabled = false;
  respawnTrigger = 0;
  deathQuest.barril = false;
}


Map::~Map()
{
}


bool Map::LoadMap(std::string filename) {

  // get maximum number of players allowed...
  max_players = atoi(g_config.getGlobalString("maxplayers").c_str());
  std::cout << ":: Player Limit: " << max_players << std::endl;

  mapTime = 0xFF;

  FILE* f;
  std::cout << ":: Loading Map from " << filename << " ... ";
  f=fopen(filename.c_str(),"r");
  if(f){
    fclose(f);
    loadMapXml(filename.c_str());
    std::cout << "[done]" << std::endl;
	addEvent(makeTask(5000, std::mem_fun(&Map::InitMap)));
    return true;
  }
  else{
    //this code is ugly but works
    //TODO improve this code to support things like
    //a quadtree to speed up everything
#ifdef __DEBUG__
    std::cout << "Loading map" << std::endl;
#endif
    FILE* dump=fopen("otserv.map", "rb");
    if(!dump){
#ifdef __DEBUG__
      std::cout << "Loading old format mapfile failed" << std::endl;
#endif
      exit(1);
    }
    Position topleft, bottomright, now;


    topleft.x=fgetc(dump)*256;	topleft.x+=fgetc(dump);
    topleft.y=fgetc(dump)*256;	topleft.y+=fgetc(dump);
    topleft.z=fgetc(dump);

    bottomright.x=fgetc(dump)*256;	bottomright.x+=fgetc(dump);
    bottomright.y=fgetc(dump)*256;	bottomright.y+=fgetc(dump);
    bottomright.z=fgetc(dump);

    int xsize= bottomright.x-topleft.x;
    int ysize= bottomright.y-topleft.y;
    int xorig=((MAP_WIDTH)-xsize)/2;
    int yorig=((MAP_HEIGHT)-ysize)/2;
    //TODO really place this map patch where it belongs

    for(int y=0; y < ysize; y++){
      for(int x=0; x < xsize; x++){
        while(true)
        {
          int id=fgetc(dump)*256;id+=fgetc(dump);
          if(id==0x00FF)
            break;
          //now.x=x+MINX;now.y=y+MINY;now.z=topleft.z;

          Item *item = new Item(id);
          if (item->isGroundTile())
          {
            setTile(xorig+x, yorig+y, 7, id);
            delete item;
          }
          else
          {
            Tile *t = getTile(xorig+x, yorig+y, 7);
            if (t)
              t->addThing(item);
          }
          //tiles[x][y]->push_back(new Item(id));
        }
      }
    }
    fclose(dump);
  }

  return true;
}



/*****************************************************************************/


OTSYS_THREAD_RETURN Map::eventThread(void *p)
{
  Map* _this = (Map*)p;

  // basically what we do is, look at the first scheduled item,
  // and then sleep until it's due (or if there is none, sleep until we get an event)
  // of course this means we need to get a notification if there are new events added
  while (true)
  {
#ifdef __DEBUG__EVENTSCHEDULER__
    std::cout << "schedulercycle start..." << std::endl;
#endif

    SchedulerTask* task = NULL;

    // check if there are events waiting...
    OTSYS_THREAD_LOCK(_this->eventLock)

      int ret;
    if (_this->eventList.size() == 0) {
      // unlock mutex and wait for signal
      ret = OTSYS_THREAD_WAITSIGNAL(_this->eventSignal, _this->eventLock);
    } else {
      // unlock mutex and wait for signal or timeout
      ret = OTSYS_THREAD_WAITSIGNAL_TIMED(_this->eventSignal, _this->eventLock, _this->eventList.top()->getCycle());
    }
    // the mutex is locked again now...
    if (ret == OTSYS_THREAD_TIMEOUT) {
      // ok we had a timeout, so there has to be an event we have to execute...
#ifdef __DEBUG__EVENTSCHEDULER__
      std::cout << "event found at " << OTSYS_TIME() << " which is to be scheduled at: " << _this->eventList.top()->getCycle() << std::endl;
#endif
      task = _this->eventList.top();
      _this->eventList.pop();
    }

    OTSYS_THREAD_UNLOCK(_this->eventLock);
    if (task) {
      (*task)(_this);
      delete task;
    }
  }

}

void Map::addEvent(SchedulerTask* event) {
  bool do_signal = false;
  OTSYS_THREAD_LOCK(eventLock)

    eventList.push(event);
  if (eventList.empty() || *event < *eventList.top())
    do_signal = true;

  OTSYS_THREAD_UNLOCK(eventLock)

    if (do_signal)
      OTSYS_THREAD_SIGNAL_SEND(eventSignal);

}

/*****************************************************************************/



Tile* Map::getTile(unsigned short _x, unsigned short _y, unsigned char _z)
{
  if (_z < MAP_LAYER)
  {
    // _x & 0x3F  is like _x % 64
    TileMap *tm = &tileMaps[_x & 1][_y & 1][_z];

    // search in the stl map for the requested tile
    TileMap::iterator it = tm->find((_x << 16) | _y);

    // ... found
    if (it != tm->end())
      return it->second;
  }
	
	 // or not
  return NULL;
}


void Map::setTile(unsigned short _x, unsigned short _y, unsigned char _z, unsigned short groundId)
{
  Tile *tile = getTile(_x, _y, _z);

  if (tile != NULL)
  {
    tile->ground = groundId;
  }
  else
  {
    tile = new Tile();
    tile->ground = groundId;
    tileMaps[_x & 1][_y & 1][_z][(_x << 16) | _y] = tile;
  }  
}



int Map::loadMapXml(const char *filename){
	xmlDocPtr doc;
	xmlNodePtr root, tile, p;
	int width, height;

	xmlLineNumbersDefault(1);
	doc=xmlParseFile(filename);
	if (!doc) {
    std::cout << "FATAL: couldnt load map. exiting" << std::endl;
    exit(1);
  }
	root=xmlDocGetRootElement(doc);
	if(xmlStrcmp(root->name,(const xmlChar*) "map")){
    xmlFreeDoc(doc);
    std::cout << "FATAL: couldnt load map. exiting" << std::endl;
    exit(1);
  }

	width=atoi((const char*)xmlGetProp(root, (const xmlChar *) "width"));
	height=atoi((const char*)xmlGetProp(root, (const xmlChar *) "height"));

	int xorig=((MAP_WIDTH)-width)/2;
	int yorig=((MAP_HEIGHT)-height)/2;
	tile=root->children;
	int numpz = 0;
	for(int y=0; y < height; y++){
	    for(int x=0; x < width; x++){
		    if (!tile) {
		    std::cout << "no tile for " << x << " / " << y << std::endl;
		    exit(1);
	    }
			const char* pz = (const char*)xmlGetProp(tile, (const xmlChar *) "pz");
			p=tile->children;
	
			while(p)
			{
				if(xmlStrcmp(p->name,(const xmlChar*) "item")==0){
					Item* myitem=new Item();
					myitem->unserialize(p);

					if (myitem->isGroundTile())
					{
						setTile(xorig+x, yorig+y, 7, myitem->getID());
						delete myitem;

						if (pz && (strcmp(pz, "1") == 0)) {
							numpz++;
							getTile(xorig+x, yorig+y, 7)->setPz();
						}
				    }
					else
					{
						Tile *t = getTile(xorig+x, yorig+y, 7);
						if (t)
						{
							if (myitem->isAlwaysOnTop())
								t->topItems.push_back(myitem);
							else
								t->downItems.push_back(myitem);
						}
					}

				}
				if(xmlStrcmp(p->name,(const xmlChar*) "npc")==0){
					std::string name = (const char*)xmlGetProp(p, (const xmlChar *) "name");
					Npc* mynpc = new Npc(name.c_str(), this);
					//first we have to set the position of our creature...
					mynpc->pos.x=xorig+x;
					mynpc->pos.y=yorig+y;
					if(!this->placeCreature(mynpc)){
						//tinky winky: "oh oh"
					}
				}
				p=p->next;
			}
			tile=tile->next;
		}
	}
	
  xmlFreeDoc(doc);
	
	return 0;
}



Creature* Map::getCreatureByID(unsigned long id)
{
  std::map<long, Creature*>::iterator i;
  for( i = playersOnline.begin(); i != playersOnline.end(); i++ )
  {
    if((i->second)->getID() == id )
    {
      return i->second;
    }
  }
  return NULL; //just in case the player doesnt exist
}

Creature* Map::getCreatureByName(const char* s)
{
  std::map<long, Creature*>::iterator i;
	std::string txt1 = s;
	std::transform(txt1.begin(), txt1.end(), txt1.begin(), upchar);

  for( i = playersOnline.begin(); i != playersOnline.end(); i++ )
	{
		std::string txt2 = (i->second)->getName();
		std::transform(txt2.begin(), txt2.end(), txt2.begin(), upchar);
		if(txt1 == txt2)
    {
      return i->second;
    }
  }
  return NULL; //just in case the player doesnt exist
}

bool Map::placeCreature(Creature* c)
{
  	if (!c->isNPC() && c->access == 0 && !c->isPremium() && playersOnline.size() >= max_players)
    return false;

	OTSYS_THREAD_LOCK(mapLock)

	Npc* npc = dynamic_cast<Npc*>(c);

	if (!c->canMovedTo(getTile(c->pos.x, c->pos.y, c->pos.z)))
  {   
      bool found =false;
      for(int cx =c->pos.x-1; cx <= c->pos.x+1 && !found; cx++){
                    for(int cy = c->pos.y-1; cy <= c->pos.y+1 && !found; cy++){
						Tile* totile = getTile(cx, cy, c->pos.z);
						if (c->canMovedTo(totile) && (!npc || !totile->isPz())){
                                            c->pos.x = cx;
                                            c->pos.y = cy;
                                            found = true;
                                        }
                                        // crap we need to find another spot
                                        
                                    }
                                }
      if(!found){
		  if (npc)
		  {
			  delete npc;
			  OTSYS_THREAD_UNLOCK(mapLock)
			  return false;
		  }
          c->pos.x = c->masterPos.x;
          c->pos.y = c->masterPos.y;
          c->pos.z = c->masterPos.z;
      }    
    }

  	// add player to the online list
	playersOnline[c->getID()] = c;
	if (npc)
		max_players++;
	//Player* player = dynamic_cast<Player*>(c);
	//if (player) {
		c->usePlayer();
	//}

  	std::cout << (uint32_t)playersOnline.size() << " of " << max_players << " players online." << std::endl;

	addEvent(makeTask(10, std::bind2nd(std::mem_fun(&Map::checkPlayer), c->id)));
	addEvent(makeTask(1900, std::bind2nd(std::mem_fun(&Map::checkPlayerAttacking), c->id)));

	Tile* tile=getTile(c->pos.x, c->pos.y, c->pos.z);
	if(!tile){
		this->setTile(c->pos.x, c->pos.y, c->pos.z, 0);
		tile=getTile(c->pos.x, c->pos.y, c->pos.z);
	}
  tile->addThing(c);

	std::vector<Creature*> list;
	getSpectators(Range(c->pos, true), list);

	for(int i = 0; i < list.size(); ++i)
	{
		list[i]->onCreatureAppear(c, true);
	}

	OTSYS_THREAD_UNLOCK(mapLock)

    return true;
}

bool Map::removeCreature(Creature* c)
{
  OTSYS_THREAD_LOCK(mapLock)
    //removeCreature from the online list

	Tile* tile = getTile(c->pos.x, c->pos.y, c->pos.z);
    std::map<long, Creature*>::iterator pit = playersOnline.find(c->getID());
  if (pit != playersOnline.end()) {
    playersOnline.erase(pit);


#ifdef __DEBUG__
    std::cout << "removing creature "<< std::endl;
#endif

    int stackpos = tile->getCreatureStackPos(c);
    tile->removeThing(c);
		
		std::vector<Creature*> list;
		getSpectators(Range(c->pos, true), list);

		for(int i = 0; i < list.size(); ++i)
		{
			list[i]->onCreatureDisappear(c, stackpos, true);
		}
  }

  std::cout << playersOnline.size() << " of " << max_players << " players online." << std::endl;

	if (tile->ground.getID() == 416)
	{
		if (tile->creatures.size() == 0 && tile->getItemCount(1320) == 0)
		{
			std::vector<Creature*> list;
			tile->ground.setID(417);
			for(int i = 0; i < list.size(); ++i)
			{
				list[i]->onTileUpdated(&c->pos);
			}
			dotileButton(c->pos.x, c->pos.y, c->pos.z, false);
		}
	}
	//Player* player = dynamic_cast<Player*>(c);
  //if (player)
    c->releasePlayer();

   OTSYS_THREAD_UNLOCK(mapLock)

    return true;
}

void Map::thingMove(Creature *player, Thing *thing,
                    unsigned short to_x, unsigned short to_y, unsigned char to_z)
{
	if (player == thing)
	{
		player->moveSelf(to_x, to_y, to_z);
		return;
	}

  OTSYS_THREAD_LOCK(mapLock)
  Tile *fromTile = getTile(thing->pos.x, thing->pos.y, thing->pos.z);

  if (fromTile)
  {
    int oldstackpos = fromTile->getThingStackPos(thing);

    thingMoveInternal(player, thing->pos.x, thing->pos.y, thing->pos.z, oldstackpos, to_x, to_y, to_z);
  }

   OTSYS_THREAD_UNLOCK(mapLock)
}

void Map::thingMoveSelf(Creature *player, Thing *thing,
                    unsigned short to_x, unsigned short to_y, unsigned char to_z)
{
  OTSYS_THREAD_LOCK(mapLock)
  Tile *fromTile = getTile(thing->pos.x, thing->pos.y, thing->pos.z);

  if (fromTile)
  {
    int oldstackpos = fromTile->getThingStackPos(thing);

    thingMoveInternal(player, thing->pos.x, thing->pos.y, thing->pos.z, oldstackpos, to_x, to_y, to_z);
  }

   OTSYS_THREAD_UNLOCK(mapLock)
}


void Map::thingMove(Creature *player,
                    unsigned short from_x, unsigned short from_y, unsigned char from_z,
                    unsigned char stackPos,
                    unsigned short to_x, unsigned short to_y, unsigned char to_z)
{
  OTSYS_THREAD_LOCK(mapLock)
  
	thingMoveInternal(player, from_x, from_y, from_z, stackPos, to_x, to_y, to_z);
  
	OTSYS_THREAD_UNLOCK(mapLock)
}

void Map::thingMoveInternal(Creature *player,
                    unsigned short from_x, unsigned short from_y, unsigned char from_z,
                    unsigned char stackPos,
                    unsigned short to_x, unsigned short to_y, unsigned char to_z)
{
	if (doTileEvents(player, from_x, from_y, from_z, to_x, to_y, to_z, stackPos))
		return;
		
	Thing *thing = NULL;
  Tile *fromTile = NULL;
  Tile *toTile   = NULL;
	Item* fromContainer = NULL;
	Item* toContainer = NULL;
		Player* p = dynamic_cast<Player*>(player);

	if(from_x == 0xFFFF && to_x == 0xFFFF) {
		if(!p)
			return;

		unsigned char from_id = from_y & 0x0F;

		if(0x40 & to_y) {
			unsigned char to_id = to_y & 0x0F;
			toContainer = p->getContainer(to_id);
		}
		else
			toContainer = p->items[to_y];

		fromContainer = p->getContainer(from_id);

		if(!(fromContainer && toContainer) || !(fromContainer->isContainer() && toContainer->isContainer()) || 
			from_z >= fromContainer->getContainerItemCount())
			return;

		Item* item = fromContainer->getItem(from_z);
		if(!item)
			return;

		if(0x40 & to_y) {
			Item *toSlot = toContainer->getItem(to_z);

			if(toSlot && toSlot->isContainer()) {
				toContainer = toSlot;
			}
		}

		bool isItemHolding = false;
		item->isContainerHolding(toContainer, isItemHolding);
		if(isItemHolding || toContainer == item || fromContainer == item /*|| item == toSlot*/) {
      player->sendCancel("This is impossible.");
			return ;
		}

		//move around an item in a container
		if(fromContainer == toContainer) {
			fromContainer->moveItem(from_z, to_z);
		}
		//move around an item between different containers
		else {
			fromContainer->removeItem(item);
			toContainer->addItem(item);
		}

		thing = item;
		
		/*
		Item* container = NULL;
		for(int i = 0; i < p->getContainerCount(); i++) {
			container  = p->getContainer(i);
			if(container && container == fromContainer) {
				player->onContainerUpdated(item, i, (toContainer == fromContainer ? i : 0xFF), from_z, to_z, true);
			}

			if(container && container == toContainer && toContainer != fromContainer) {
				player->onContainerUpdated(item, 0xFF, i, from_z, to_z, false);
			}
		}
		*/
		//return;
	}
	else if(from_x == 0xFFFF && to_x != 0xFFFF) {
		/*
		Player* p = dynamic_cast<Player*>(player);
		if(!p)
			return;

		toTile = getTile(to_x, to_y, to_z);

		if(0x40 & from_y) {
			unsigned char from_id = from_y & 0x0F;
			fromContainer = p->getContainer(from_id);
			if(!fromContainer || !fromContainer->isContainer())
				return;
			
			thing = fromContainer->getItem(from_z);
		}
		else {
			thing = p->items[from_y];
			fromContainer = p->items[from_y];
		}
		*/
		return;
	}
	else if(from_x != 0xFFFF && to_x == 0xFFFF) {
		/*
		Player* p = dynamic_cast<Player*>(player);
		if(!p)
			return;

		fromTile = getTile(from_x, from_y, from_z);
		thing = fromTile->getThingByStackPos(stackPos);

		if(0x40 & to_y) {
			unsigned char to_id = to_y & 0x0F;
			toContainer = p->getContainer(to_id);
			if(!toContainer || !toContainer->isContainer())
				return;

			Item *toSlot = toContainer->getItem(to_z);

			if(toSlot && toSlot->isContainer()) {
				toContainer = toSlot;
			}
		}
		else {
			toContainer = p->items[to_y];
		}
		*/
		return;
	}
	else {
		thing = getTile(from_x, from_y, from_z)->getThingByStackPos(stackPos);
    fromTile = getTile(from_x, from_y, from_z);
    toTile   = getTile(to_x, to_y, to_z);
	}

#ifdef __DEBUG__
				/*				std::cout << "moving"
				
				<< ": from_x: "<< (int)from_x << ", from_y: "<< (int)from_y << ", from_z: "<< (int)from_z
				<< ", stackpos: "<< (int)stackPos
				<< ", to_x: "<< (int)to_x << ", to_y: "<< (int)to_y << ", to_z: "<< (int)to_z
				
				<< std::endl;*/
#endif

  if (thing)
  {
		Creature* creature = dynamic_cast<Creature*>(thing);
		Item* item = dynamic_cast<Item*>(thing);
    if (player->isPlayer() && player->access == 0 && creature && (creature->access != 0 || (creature->getName() == "Demon" || creature->getName() == "Behemoth" || creature->getName() == "Demon Lord" || creature->getName() == "Death"))) {
      player->sendCancel("You cannot move this creature.");
      return;
    }
    Player* playerMoving = dynamic_cast<Player*>(creature);
    Position oldPos;
    oldPos.x = from_x;
    oldPos.y = from_y;
    oldPos.z = from_z;
	
    if ((fromTile != NULL || fromContainer) && (toTile != NULL || toContainer))
    {
		if (p && p->teleporting)
			p->sendCancel("");
		else
      if (player->access == 0 && fromTile && ((abs(from_x - player->pos.x) > 1) ||
          (abs(from_y - player->pos.y) > 1)))
      {
        player->sendCancel("Too far away...");
      }
			else if (player->access == 0 && ((abs((fromContainer ? player->pos.x : oldPos.x) - (toContainer ? player->pos.x : to_x)) > thing->throwRange) ||
               (abs((fromContainer ? player->pos.y : oldPos.y) - (toContainer ? player->pos.y : to_y)) > thing->throwRange)))
      {
        player->sendCancel("Not there...");
      }
			else if(player->access == 0 && !canThrowItemTo((fromContainer ? player->pos : Position(from_x, from_y, from_z)),
															(toContainer ? player->pos : Position(to_x, to_y, to_z)), false)) {
				player->sendCancel("You cannot throw there.");
			}
			else if (player->access == 0 && toTile && !thing->canMovedTo(toTile))
      {
        if (player == thing)
          player->sendCancelWalk("Sorry, not possible...");
        else
          player->sendCancel("Sorry, not possible...");
      }
      else if (player->access == 0 && playerMoving && toTile->isPz() && playerMoving->pzLocked) {
          if (player == thing && player->pzLocked)
            player->sendCancelWalk("You can't enter a protection zone after attacking another creature.");
          else if (playerMoving->pzLocked)
            player->sendCancel("Sorry, not possible...");
      }
      else if (player->access == 0 && playerMoving && fromTile->isPz() && player != thing) {
            player->sendCancel("Sorry, not possible...");
      } 
			else if (fromTile && fromTile->splash == thing && fromTile->splash->isNotMoveable()) {
				player->sendCancel("You cannot move this object.");
#ifdef __DEBUG__
				cout << player->Creature::getName() << " is trying to move a splash item!" << std::endl;
#endif
			}
			else if (item && (item->isNotMoveable() || item->getID() == 1294)) {
				player->sendCancel("You cannot move this object.");
#ifdef __DEBUG__
				cout << player->Creature::getName() << " is trying to move an unmoveable item!" << std::endl;
#endif
			}
			
      else
      {
				if(fromContainer || toContainer) {
					Player* p = dynamic_cast<Player*>(player);
						if(!p)
							return;

					thing->pos.x = to_x;
					thing->pos.y = to_y;
					thing->pos.z = to_z;

					//Throw equipment item on the floor
					if(toTile && !(fromTile && toContainer) && (fromContainer == thing))
					{
						/*
						p->items[from_y] = NULL;
						toTile->addThing(thing);

						creatureBroadcastTileUpdated(thing->pos);
						player->sendInventory();
						*/
						return;
					}
					//Drop item on floor
					else if(toTile && fromContainer && !toContainer)
					{
						fromContainer->removeItem(item);
						toTile->addThing(thing);

						for(int i = 0; i < p->getContainerCount(); i++) {
							if(p->getContainer(i) == fromContainer) {
								player->onContainerUpdated(item, i, 0xFF, from_z, 0xFF, true);
							}
						}

						creatureBroadcastTileUpdated(thing->pos);
						return;
					}
					//Pickup equipment item from the floor
					else if(fromTile && !(toTile && fromContainer) && !(0x40 & to_y) && p->items[to_y] == toContainer && !toContainer->isContainer())
					{
						/*
						NetworkMessage msg;
						if(p->items[to_y] != NULL) {
							fromTile->removeThing(thing);

							Thing* fromThing = p->items[to_y];
							fromThing->pos.x = from_x;
							fromThing->pos.y = from_y;
							fromThing->pos.z = from_z;
							fromTile->addThing(fromThing);

							p->items[to_y] = NULL;
							msg.AddPlayerInventoryItem(p, to_y);
							msg.AddByte(0x6A);
							msg.AddPosition(fromThing->pos);
							//Item item = Item(target->lookcorpse);
							//msg.AddItem(&item);
						}

						p->items[to_y] = item;
						creatureBroadcastTileUpdated(Position(from_x, from_y, from_z));
						//player->sendInventory();
						*/
						return;
					}
					//Pickup item from the floor to container
					else if(fromTile && toContainer && !fromContainer)
					{
						if(fromTile->removeThing(thing)) {
							toContainer->addItem(item);
						
							/*
							for(int i = 0; i < p->getContainerCount(); i++) {
								if(p->getContainer(i) == toContainer) {
									player->onContainerUpdated(item, 0xFF, i, 0xFF, 0, false);
								}
							}
							
							creatureBroadcastTileUpdated(Position(from_x, from_y, from_z));
							*/
						}
						return;
					}
					else if(toContainer && fromContainer) {
						Item* container = NULL;
						for(int i = 0; i < p->getContainerCount(); i++) {
							container  = p->getContainer(i);
							if(container && container == fromContainer) {
								player->onContainerUpdated(item, i, (toContainer == fromContainer ? i : 0xFF), from_z, to_z, true);
							}

							if(container && container == toContainer && toContainer != fromContainer) {
								player->onContainerUpdated(item, 0xFF, i, from_z, to_z, false);
							}
						}
						return;
					}
					else
						return;

					/*
					if(fromContainer && toTile) {
						fromContainer->removeItem(item);
						toTile->addThing(thing);
					}
					else if(fromTile && toContainer) {
						std::vector<Creature*> list;
						getSpectators(thing->pos, list, &Range(thing->pos.x - 1, thing->pos.x + 1, 
																									thing->pos.y - 1, thing->pos.y + 1));
						for(int i = 0; i < list.size(); i++) {
							
							Player* spec = dynamic_cast<Player*>(list[i]);
							if(!spec)
								continue;
							
							if(spec != player) {
								unsigned char containerid =  spec->getContainerID(toContainer);
								//if(containerid != 0xFF)
							 	//	spec->onContainerClosed(containerid);
							}
						}

						if(fromTile->removeThing(thing))
							toContainer->addItem(item);

					}

					Item* container = NULL;
					for(int i = 0; i < p->getContainerCount(); i++) {
						container  = p->getContainer(i);
						if(container && container == fromContainer) {
							player->onContainerUpdated(item, i, (toContainer == fromContainer ? i : 0xFF), from_z, to_z, true);
						}

						if(container && container == toContainer && toContainer != fromContainer) {
							player->onContainerUpdated(item, 0xFF, i, from_z, to_z, false);
						}
					}

					creatureBroadcastTileUpdated((fromTile ? Position(from_x, from_y, from_z) : Position(to_x, to_y, to_z)));

					thing->pos.x = to_x;
          thing->pos.y = to_y;
          thing->pos.z = to_z;

					return;
					*/
				}

        if (!fromTile || !toTile)
          return;

        int oldstackpos = fromTile->getThingStackPos(thing);
        if (fromTile->removeThing(thing))
        {
					toTile->addThing(thing);

          thing->pos.x = to_x;
          thing->pos.y = to_y;
          thing->pos.z = to_z;

		  unsigned short gid = toTile->ground.getID();

					if (creature) {
            // we need to update the direction the player is facing to...
            // otherwise we are facing some problems in turning into the
            // direction we were facing before the movement
            // check y first cuz after a diagonal move we lock to east or west
			Player* p = (Player*)thing;
			if (to_y < oldPos.y) p->direction = NORTH;
			if (to_y > oldPos.y) p->direction = SOUTH;
			if (to_x > oldPos.x) p->direction = EAST;
			if (to_x < oldPos.x) p->direction = WEST;

			if (playerMoving)
			{
				if ( gid == 385 || gid == 387 || gid == 394 || gid == 411 || gid == 413 || gid == 468)
					dotileTeleport(playerMoving, to_x, to_y);
				else //if (gid != 416 && gid != 417)
				{
					unsigned short tid = 0;
					ItemVector::iterator iit;
					for (iit = toTile->topItems.begin(); iit != toTile->topItems.end(); iit++)
					{
						tid = (*iit)->getID();
						if ((tid == 1123 || tid == 1125) && player == playerMoving)
						{
							dotileTeleport(playerMoving, to_x, to_y);
							break;
						}
					}
					if (tid != 1123 && tid != 1125)
					{
						for (iit = toTile->downItems.begin(); iit != toTile->downItems.end(); iit++)
						{
							tid = (*iit)->getID();
							if (playerMoving->access == 0 && (tid == 1180 || tid == 1184 || tid == 1188 || tid == 1185 || tid == 1183))
							{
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
									{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}
								};

								MagicEffectAreaClass me;
								me.animationEffect = 0;
								if (tid == 1180 || tid == 1185)
									me.damageEffect = NM_ME_HITBY_FIRE;
								else if (tid == 1183)
									me.damageEffect = NM_ME_POISEN_RINGS;
								else if (tid == 1184 || tid == 1188)
									me.damageEffect = NM_ME_ENERGY_DAMAGE;
								me.areaEffect = 0;
								me.offensive = false;
								me.centerpos = playerMoving->pos;
								memcpy(&me.area, area, sizeof(area));
								me.direction = 1;
								me.animationcolor = 0xB4; 
								NetworkMessage msg;
								if (tid == 1180 || tid == 1185) {
									me.minDamage = -20;
									me.maxDamage = -20;
									playerMoving->burningTicks = 17000;
									msg.AddTextMessage(MSG_EVENT, "You are burning.");
								}
								else if (tid == 1183) {
									me.minDamage = -15;
									me.maxDamage = -15;
									playerMoving->poisonTicks = 25000;
									msg.AddTextMessage(MSG_EVENT, "You are poisoned.");
								}
								else if (tid == 1184 || tid == 1188)
								{
									me.minDamage = -30;
									me.maxDamage = -30;
									playerMoving->energyTicks = 13000;
									msg.AddTextMessage(MSG_EVENT, "You are electrocuted.");
								}
								playerMoving->sendNetworkMessage(&msg);
								creatureMakeMagic(playerMoving, &me);
								playerMoving->sendIcons();
								break;
							}
						}
					}
				}
			}
            
            if(playerMoving && creature->attackedCreature != 0){
				Creature* c = getCreatureByID(creature->attackedCreature);
				if(c){      
					if((std::abs(creature->pos.x-c->pos.x) > 8) ||
						(std::abs(creature->pos.y-c->pos.y) > 5) ||
						(creature->pos.z != c->pos.z)){                      
							playerMoving->sendCancelAttacking();
						}
				}
            }
					} // if creature
					
					std::vector<Creature*> list;
					getSpectators(Range(min(oldPos.x, (int)to_x) - 9, max(oldPos.x, (int)to_x) + 9,
														min(oldPos.y, (int)to_y) - 7, max(oldPos.y, (int)to_y) + 7, oldPos.z, true), list);
					if (!playerMoving || (playerMoving && (playerMoving == player || playerMoving->invisible == false)))
					{
						for(int i = 0; i < list.size(); ++i)
						{
							list[i]->onThingMove(player, thing, &oldPos, oldstackpos);
						}
					}
							
					if(fromTile->getThingCount() > 8) {
								cout << "Pop-up item from below..." << std::endl;

						//We need to pop up this item
						Thing *newthing = fromTile->getThingByStackPos(9);

						if(newthing != NULL) {
							creatureBroadcastTileUpdated(newthing->pos /*&oldPos*/);
						}
					}

					if (gid == 417) // botao
					{
						if (playerMoving || (item && item->getID() == 1320))
						{
							toTile->ground.setID(416);
							for(int i = 0; i < list.size(); ++i)
							{
								list[i]->onTileUpdated(&thing->pos);
							}
							dotileButton(to_x, to_y, to_z, true);
						}
					}
					if (fromTile->ground.getID() == 416)
					{
						if ((playerMoving || (item && item->getID() == 1320)) && fromTile->creatures.size() == 0 && fromTile->getItemCount(1320) == 0)
						{
							fromTile->ground.setID(417);
							for(int i = 0; i < list.size(); ++i)
							{
								list[i]->onTileUpdated(&oldPos);
							}
							dotileButton(from_x, from_y, from_z, false);
						}
					}
				}
			}
    }
  }
}

void Map::getSpectators(const Range& range, std::vector<Creature*>& list)
{
	CreatureVector::iterator cit;
	//for (int z = range.startz; z <= range.endz; z++) {
		for (int x = range.startx; x <= range.endx; x++)
		{
			for (int y = range.starty; y <= range.endy; y++)
			{
				Tile *tile = getTile(x, y, 7); //range.endz);
				if (tile)
				{
					for (cit = tile->creatures.begin(); cit != tile->creatures.end(); cit++) {					
						list.push_back((*cit));
					}
				}
			}
		}
	//}
}

void Map::creatureBroadcastTileUpdated(const Position& pos)
{
	std::vector<Creature*> list;
	getSpectators(Range(pos, true), list);

	for(int i = 0; i < list.size(); ++i)
	{
		list[i]->onTileUpdated(&pos);
	}
}

void Map::creatureTurn(Creature *creature, Direction dir)
{
	OTSYS_THREAD_LOCK(mapLock)

    if (creature->direction != dir)
    {
      creature->direction = dir;

      int stackpos = getTile(creature->pos.x, creature->pos.y, creature->pos.z)->getThingStackPos(creature);

			std::vector<Creature*> list;
			getSpectators(Range(creature->pos, true), list);

			for(int i = 0; i < list.size(); ++i)
			{
				Player* p = dynamic_cast<Player*>(list[i]);
				if (p && p->invisible)
					continue;
				list[i]->onCreatureTurn(creature, stackpos);
			}
    }

   OTSYS_THREAD_UNLOCK(mapLock)
}


void Map::creatureSay(Creature *creature, unsigned char type, const std::string &text)
{
  OTSYS_THREAD_LOCK(mapLock)

	// It was no command, or it was just a player
	//else {
		std::vector<Creature*> list;

		if (type == 14)
			getSpectators(Range(creature->pos.x - 16, creature->pos.x + 16,
										creature->pos.y - 12, creature->pos.y + 12,
										max(creature->pos.z - 1, 0), min(creature->pos.z + 1, MAP_LAYER - 1)), list);
		else
			getSpectators(Range(creature->pos), list);

		for(int i = 0; i < list.size(); ++i)
		{
			list[i]->onCreatureSay(creature, type, text);
		}

    /*
		CreatureVector::iterator cit;

		for (int x = creature->pos.x - 8; x <= creature->pos.x + 8; x++)
			for (int y = creature->pos.y - 6; y <= creature->pos.y + 6; y++)
			{
				Tile *tile = getTile(x, y, 7);
				if (tile)
				{
					for (cit = tile->creatures.begin(); cit != tile->creatures.end(); cit++)
					{
						(*cit)->onCreatureSay(creature, type, text);
					}
				}
			}
			*/
	//}


	OTSYS_THREAD_UNLOCK(mapLock)
}


void Map::creatureChangeOutfit(Creature *creature)
{
  OTSYS_THREAD_LOCK(mapLock)

	std::vector<Creature*> list;
	getSpectators(Range(creature->pos, true), list);

	for(int i = 0; i < list.size(); ++i)
	{
		list[i]->onCreatureChangeOutfit(creature);
	}

  OTSYS_THREAD_UNLOCK(mapLock)
}

void Map::creatureWhisper(Creature *creature, const std::string &text)
{
  OTSYS_THREAD_LOCK(mapLock)

	std::vector<Creature*> list;
	getSpectators(Range(creature->pos), list);

	for(int i = 0; i < list.size(); ++i)
	{
		if(abs(creature->pos.x - list[i]->pos.x) > 1 || abs(creature->pos.y - list[i]->pos.y) > 1)
			list[i]->onCreatureSay(creature, 2, std::string("pspsps"));
		else
			list[i]->onCreatureSay(creature, 2, text);
	}

	/*
  CreatureVector::iterator cit;
  for (int x = creature->pos.x - 8; x <= creature->pos.x + 8; x++)
    for (int y = creature->pos.y - 6; y <= creature->pos.y + 6; y++)
    {
      Tile *tile = getTile(x, y, 7);
      if (tile)
      {
        for (cit = tile->creatures.begin(); cit != tile->creatures.end(); cit++)
        {
            if(abs(creature->pos.x - x) >1 || abs(creature->pos.y - y) >1)
                      (*cit)->onCreatureSay(creature, 2, std::string("pspsps"));
            else (*cit)->onCreatureSay(creature, 2, text);
        }
      }
    }
	*/
  OTSYS_THREAD_UNLOCK(mapLock)
}

void Map::creatureYell(Creature *creature, std::string &text)
{
  OTSYS_THREAD_LOCK(mapLock)

		Player* player = dynamic_cast<Player*>(creature);
  if(player && player->access == 0 && player->exhaustedTicks >=1000) {
      player->exhaustedTicks += (long)g_config.getGlobalNumber("exhaustedadd", 0);
      NetworkMessage msg;
      msg.AddTextMessage(MSG_SMALLINFO, "You are exhausted.");
      player->sendNetworkMessage(&msg);
  }
  else {
      creature->exhaustedTicks = (long)g_config.getGlobalNumber("exhausted", 0);
      std::transform(text.begin(), text.end(), text.begin(), upchar);

			std::vector<Creature*> list;
			getSpectators(Range(creature->pos.x - 18, creature->pos.x + 18,
										 		  creature->pos.y - 14, creature->pos.y + 14,
													max(creature->pos.z - 3, 0), min(creature->pos.z + 3, MAP_LAYER - 1)), list);

			for(int i = 0; i < list.size(); ++i)
			{
				list[i]->onCreatureSay(creature, 3, text);
			}
  }    
  
	OTSYS_THREAD_UNLOCK(mapLock)
}


void Map::creatureSpeakTo(Creature *creature, const std::string &receiver, const std::string &text)
{
  OTSYS_THREAD_LOCK(mapLock) 
  Creature* c = getCreatureByName(receiver.c_str());
  if(c)
  c->onCreatureSay(creature, 4, text);
  OTSYS_THREAD_UNLOCK(mapLock)
}


void Map::creatureBroadcastMessage(Creature *creature, const std::string &text)
{
  if(creature->access == 0) 
	  return;

  OTSYS_THREAD_LOCK(mapLock)

	std::map<long, Creature*>::iterator cit;
  for (cit = playersOnline.begin(); cit != playersOnline.end(); cit++)
  {
		cit->second->onCreatureSay(creature, 9, text);
	}

	OTSYS_THREAD_UNLOCK(mapLock)
}

void Map::creatureToChannel(Creature *creature, unsigned char type, const std::string &text, unsigned short channelId)
{

  OTSYS_THREAD_LOCK(mapLock)

	std::map<long, Creature*>::iterator cit;
  for (cit = channel.begin(); cit != channel.end(); cit++)
  {
	   Creature* c = getCreatureByID(cit->first);
	   if (c)
	   {
		Player* player = dynamic_cast<Player*>(c);
		if(player)
			player->sendToChannel(creature, type, text, channelId);
	   }
	}

	OTSYS_THREAD_UNLOCK(mapLock)
}

void Map::getAreaTiles(Position pos, const unsigned char area[14][18], unsigned char dir, std::list<tiletargetdata>& list)
{
	tiletargetdata tt;

	Position tpos = pos;
	tpos.x -= 8;
	tpos.y -= 6;

	for(int y = 0; y < 14; y++) {
		for(int x = 0; x < 18; x++) {
			if(area[y][x] == dir) {
				Tile *t = getTile(tpos.x, tpos.y, tpos.z);
				if(t /*&& !t->isBlocking()*/ && canThrowItemTo(pos, tpos, false)) {
					tt.pos = tpos;
					tt.targetCount = t->creatures.size();
					tt.thingCount = t->getThingCount();
					list.push_back(tt);
				}
			}
			tpos.x += 1;
		}
		
		tpos.x -= 18;
		tpos.y += 1;
	}
}

bool Map::creatureMakeMagic(Creature *creature, const MagicEffectClass* me)
{
	//const MagicSpellConditionClass* magicCondition = dynamic_cast<const MagicSpellConditionClass*>(me);
	const MagicEffectInstantSpellClass* magicInstant = dynamic_cast<const MagicEffectInstantSpellClass*>(me);
	const MagicEffectRuneClass* magicRune = dynamic_cast<const MagicEffectRuneClass*>(me);
	const MagicEffectAreaClass* magicArea = dynamic_cast<const MagicEffectAreaClass*>(me);
	const MagicEffectGroundClass* magicGround = dynamic_cast<const MagicEffectGroundClass*>(me);

	if(/*!magicCondition &&*/ me->offensive && !creatureOnPrepareAttack(creature, me->centerpos))
		return false;

	if(!((std::abs(creature->pos.x-me->centerpos.x) <= 8) && (std::abs(creature->pos.y-me->centerpos.y) <= 6) &&
		(creature->pos.z == me->centerpos.z)))
		return false;

#ifdef __DEBUG__
	cout << "creatureMakeMagic: " << creature->getName() << ", x: " << me->centerpos.x << ", y: " << me->centerpos.y << ", z: " << me->centerpos.z << std::endl;
#endif

	Player* player = dynamic_cast<Player*>(creature);
	if(player) {
		if(player->access == 0) {
			if(/*!magicCondition &&*/ !(!me->offensive && me->minDamage<0) && player->exhaustedTicks >= 1000) {
				NetworkMessage msg;
				msg.AddMagicEffect(player->pos, NM_ME_PUFF);
				msg.AddTextMessage(MSG_SMALLINFO, "You are exhausted.");
				player->sendNetworkMessage(&msg);
				player->exhaustedTicks += (long)g_config.getGlobalNumber("exhaustedadd", 0);
				return false;
			}
			else if(magicInstant) {
				if(player->mana < magicInstant->manaCost) {
					NetworkMessage msg;
					msg.AddMagicEffect(player->pos, NM_ME_PUFF);
					msg.AddTextMessage(MSG_SMALLINFO, "You do not have enough mana.");
					player->sendNetworkMessage(&msg);
					return false;
				}
				else
					player->mana -= magicInstant->manaCost;
			}
			else if(magicRune && magicRune->offensive && magicRune->centerpos == player->pos) {
				NetworkMessage msg;
				msg.AddMagicEffect(player->pos, NM_ME_PUFF);
				msg.AddTextMessage(MSG_SMALLINFO, "You cannot attack yourself.");
				player->sendNetworkMessage(&msg);
				return false;
			}
		}
	}
	
	if(magicGround) {
		Tile *groundtile = getTile(me->centerpos.x, me->centerpos.y, me->centerpos.z);
		if(!groundtile)
			return false;

		if(Item::items[magicGround->groundID].blocking && (groundtile->isBlocking() || !groundtile->creatures.empty())) {
			if(player) {
				if(!groundtile->creatures.empty()) {
					player->sendCancel("There is not enough room.");

					NetworkMessage msg;
					msg.AddMagicEffect(player->pos, NM_ME_PUFF);
					player->sendNetworkMessage(&msg);
				}
				else {
					player->sendCancel("You cannot throw there.");
				}
			}

			return false;
		}
	}
	
	if(player && player->access == 0 && !(!me->offensive && me->minDamage<0) && (magicArea || getTile(me->centerpos.x, me->centerpos.y, me->centerpos.z)->creatures.size() > 0)) {
		if(me->offensive && creature->pos != me->centerpos)
			player->pzLocked = true;

		creature->exhaustedTicks = (long)g_config.getGlobalNumber("exhausted", 0);
	}

	if (creature->pos != me->centerpos && me->offensive && player && player->access == 0 && !(!me->offensive && me->minDamage<0)) {
	    player->inFightTicks = (long)g_config.getGlobalNumber("pzlocked", 0);
	    player->sendIcons();
	}

	std::list<tiletargetdata> tilelist;
	std::list<tiletargetdata>::const_iterator tl;

	if(magicArea || magicInstant) {
		getAreaTiles(magicArea->centerpos, magicArea->area, magicArea->direction, tilelist);
	}
	else {
		Tile *t = getTile(me->centerpos.x, me->centerpos.y, me->centerpos.z);
		if(t) {
			tiletargetdata tt;
			tt.pos = me->centerpos;
			tt.targetCount = t->creatures.size();
			tt.thingCount = t->getThingCount();
			tilelist.push_back(tt);
		}
	}

	std::vector<Creature*> spectatorlist;
	getSpectators(Range(min(creature->pos.x, me->centerpos.x) - 14, max(creature->pos.x, me->centerpos.x) + 14,
											min(creature->pos.y, me->centerpos.y) - 11, max(creature->pos.y, me->centerpos.y) + 11,
											creature->pos.z), spectatorlist);

	Tile *attackertile = getTile(creature->pos.x,  creature->pos.y, creature->pos.z);
	Tile *targettile = NULL;

	CreatureVector::iterator cit;
	typedef std::pair<Creature*, struct targetdata> targetitem;
	std::vector<targetitem> targetvec;
	std::vector<targetitem>::const_iterator tv;
	targetitem ti;

	//Apply the permanent effect to the map
	for(tl = tilelist.begin(); tl != tilelist.end(); tl++) {
		targettile = getTile(tl->pos.x,  tl->pos.y, tl->pos.z);

		if(!targettile)
			continue;
		
		if(me->offensive && creature->access == 0 && targettile->isPz())
			continue;

		for(cit = targettile->creatures.begin(); cit != targettile->creatures.end(); cit++) {
			Creature* target = (*cit);
			Player* targetPlayer = dynamic_cast<Player*>(target);

			int damage = 0;
			int manaDamage = 0;

			if((!me->offensive || (target != creature || magicGround)) && !(me->offensive && creature->isNPC() && target->isNPC() && creature->getName() == target->getName())) {
				if(target->access == 0)
					damage = random_range(me->minDamage, me->maxDamage);

				if(!me->offensive)
					damage = -damage;
				else if (player && targetPlayer)
					damage >>= 1;

				if(creature->access != 0 && target->access == 0)
					damage += (me->offensive ? 1337 : -1337);

				if (damage > 0) {
					if(targetPlayer && target->access ==0 && !(!me->offensive && me->minDamage<0)){
						targetPlayer->inFightTicks = (long)g_config.getGlobalNumber("pzlocked", 0);
						targetPlayer->sendIcons();
					}

					if (!targetPlayer)
						updateAttackList(target, creature, damage);
						
					if ((me->manaDamage || target->manaShieldTicks >= 1000) && (damage < target->mana) ){
						manaDamage = damage;
						damage = 0;
					}
					else if (!me->manaDamage && target->manaShieldTicks >= 1000 && (damage > target->mana) ){
						manaDamage = target->mana;
						damage -= manaDamage;
					}
					else if (me->manaDamage && (damage > target->mana) ){
						manaDamage = target->mana;
						damage = 0;
					}
					else if((target->manaShieldTicks < 1000) && (damage > target->health))
						damage = target->health;
					else if (target->manaShieldTicks >= 1000 && (damage > (target->health + target->mana))){
						damage = target->health;
						manaDamage = target->mana;
					}

					if(target->manaShieldTicks < 1000)
						target->drainHealth(damage);
					else if(manaDamage >0){
						target->drainHealth(damage);
						target->drainMana(manaDamage);
					}
					else
						target->drainMana(damage);
				} else {
					int newhealth = target->health - damage;
					if(newhealth > target->healthmax)
						newhealth = target->healthmax;
						
					target->health = newhealth;

					damage = target->health - newhealth;
					manaDamage = 0;
				}
			}

			ti.first = target;
			ti.second.damage = damage;
			ti.second.manaDamage = manaDamage;
			ti.second.stackpos = targettile->getCreatureStackPos(target);
			ti.second.hadSplash = targettile->splash != NULL;
			
			targetvec.push_back(ti);
		}

		if(magicGround) {
			//if(!targettile->isBlocking()) {
			Item* item = new Item(magicGround->groundID);
			item->pos = tl->pos;
			targettile->addThing(item);

			unsigned short decayTime = Item::items[magicGround->groundID].decayTime;
			addEvent(makeTask(decayTime * 1000, std::bind2nd(std::mem_fun(&Map::decayItem), item)));
			//}
		}
	}
	
	//Remove player from tile, add bodies/blood to the map
	std::map<Tile*, int> tileBodyCountMap; //optimization to save bandwidth
	for(tv = targetvec.begin(); tv != targetvec.end(); tv++) {
		Creature* target = tv->first;
		Player* targetPlayer = dynamic_cast<Player*>(target);
		Tile *targettile = getTile(target->pos.x, target->pos.y, target->pos.z);

		if(me->physical && tv->second.damage > 0) {
			if (!targettile->splash)
			{
				Item *item = new Item(1437, 2);
				item->pos = target->pos;
				targettile->splash = item;

				unsigned short decayTime = Item::items[1437].decayTime;
				targettile->decaySplashAfter = OTSYS_TIME() + decayTime*1000;
				addEvent(makeTask(decayTime*1000, std::bind2nd(std::mem_fun(&Map::decaySplash), targettile->splash)));
			}
		}

		if (target->health <= 0) {
			if(tv->second.stackpos < 10) {
				if(tileBodyCountMap.find(targettile) == tileBodyCountMap.end())
					tileBodyCountMap[targettile] = 1;
				else {
					tileBodyCountMap[targettile]++;
				}
			}			
			
			broadcastExpPoints(target);
			playersOnline.erase(playersOnline.find(target->getID()));
			targettile->removeThing(target);
			//NetworkMessage msg;
			//creature->experience += (int)(target->experience * 0.1);
		//	if(player){
       // msg.AddPlayerStats(player);
		//	  player->sendNetworkMessage(&msg);
      //}
			Item *item = new Item(target->lookcorpse);
			/*
			if(item->isContainer() && targetPlayer) {
				item->addItem(targetPlayer->items[SLOT_BACKPACK]);
				targetPlayer->items[SLOT_BACKPACK] = NULL;
			}
			*/

			item->pos = target->pos;
			targettile->addThing(item);

			unsigned short decayTime = Item::items[item->getID()].decayTime;
			addEvent(makeTask(decayTime*1000, std::bind2nd(std::mem_fun(&Map::decayItem), item)));
			//broadcastExpPoints(target);
			//target->releasePlayer();
			if (target->isNPC())
			{
				addEvent(makeTask(5000, std::bind2nd(std::mem_fun(&Map::deleteCreature), target)));
				max_players--;
			}
		}
	}

	std::vector<Tile*> tileBloodVec; //keep track of the blood splashes (only 1 msg / tile / spectator 
	std::vector<Tile*> tileUpdatedVec;

	NetworkMessage msg;
	//Create a network message for each spectator
	for(int i = 0; i < spectatorlist.size(); ++i) {
		Player* spectator = dynamic_cast<Player*>(spectatorlist[i]);
		
		if(!spectator)
			continue;

		msg.Reset();
		tileBloodVec.clear();
		tileUpdatedVec.clear();

		if((!magicRune || targetvec.size() > 0) && me->animationEffect > 0 && (spectator->CanSee(creature->pos.x, creature->pos.y) || spectator->CanSee(me->centerpos.x, me->centerpos.y)))
			msg.AddDistanceShoot(creature->pos, me->centerpos, me->animationEffect);

		for(tl = tilelist.begin(); tl != tilelist.end(); tl++) {
			Tile *targettile = getTile(tl->pos.x,  tl->pos.y, tl->pos.z);

			if(!targettile)
				continue;

			if(tl->thingCount > 9 && tileBodyCountMap[targettile] > 0) {
				if(std::find(tileUpdatedVec.begin(), tileUpdatedVec.end(), targettile) == tileUpdatedVec.end()) {
					tileUpdatedVec.push_back(targettile);
					spectatorlist[i]->onTileUpdated(&tl->pos);
				}

#if __DEBUG__
				std::cout << "pop-up item" << std::endl;
#endif
			}

			if(magicGround && (creature->access!=0 || (creature->access == 0 && !targettile->isPz())) && spectator->CanSee(tl->pos.x, tl->pos.y)) {
				if(std::find(tileUpdatedVec.begin(), tileUpdatedVec.end(), targettile) == tileUpdatedVec.end()) {

					msg.AddByte(0x6a);
					msg.AddPosition(tl->pos);
					Item item = Item(magicGround->groundID);
					msg.AddItem(&item);
				}

				if(magicGround->maxDamage == 0) {
					continue;
				}
			}
			if(tl->targetCount == 0 && spectator->CanSee(tl->pos.x, tl->pos.y)) {
				if(magicArea && (creature->access != 0 || !targettile->isPz())) {
					if(magicArea->areaEffect != 0xFF)
						msg.AddMagicEffect(tl->pos, magicArea->areaEffect);
				}
				else if(magicRune)
					msg.AddMagicEffect(creature->pos, NM_ME_PUFF);
			}
		}

		for(tv = targetvec.begin(); tv != targetvec.end(); tv++) {
			Creature *target = tv->first;
			Tile *targettile = getTile(target->pos.x, target->pos.y, target->pos.z);
			int damage = tv->second.damage;
			int manaDamage = tv->second.manaDamage;
			unsigned char targetstackpos = tv->second.stackpos;
			bool hadSplash = tv->second.hadSplash;

			if(spectator->CanSee(target->pos.x, target->pos.y))
			{
				if(me->physical && damage > 0)
					msg.AddMagicEffect(target->pos, NM_ME_DRAW_BLOOD);
					
				msg.AddMagicEffect(target->pos, me->damageEffect);

				if(damage != 0) {
					std::stringstream dmg;
					dmg << std::abs(damage);
					msg.AddAnimatedText(target->pos, me->animationcolor, dmg.str());
				}

				if(manaDamage > 0){
					if (target->manaShieldTicks >= 1000)
						msg.AddMagicEffect(target->pos, NM_ME_LOOSE_ENERGY);
					std::stringstream manaDmg;
					manaDmg << std::abs(manaDamage);
					msg.AddAnimatedText(target->pos, 2, manaDmg.str());
				}

				if (target->health <= 0)
				{            
          //std::stringstream exp;
          //exp << (int)(target->experience * 0.1);
         // msg.AddAnimatedText(creature->pos, 983, exp.str());               

					if(std::find(tileUpdatedVec.begin(), tileUpdatedVec.end(), targettile) == tileUpdatedVec.end()) {
#if __DEBUG__
						std::cout << "remove character " << "targetstackpos: "<< (int) targetstackpos << std::endl;
#endif
						if(targetstackpos < 10) {
							// remove character
							msg.AddByte(0x6c);
							msg.AddPosition(target->pos);
							msg.AddByte(targetstackpos);
							msg.AddByte(0x6a);
							msg.AddPosition(target->pos);
							Item item = Item(target->lookcorpse);
							msg.AddItem(&item);
						}
					}
				}
				else {
					msg.AddCreatureHealth(target);
        }

				if(me->physical && damage > 0)
				{
					if(std::find(tileUpdatedVec.begin(), tileUpdatedVec.end(), targettile) == tileUpdatedVec.end()) {
						if(std::find(tileBloodVec.begin(), tileBloodVec.end(), targettile) == tileBloodVec.end()) {
							tileBloodVec.push_back(targettile);

							// fresh blood, first remove od
							if (hadSplash)
							{
								msg.AddByte(0x6c);
								msg.AddPosition(target->pos);
								msg.AddByte(1);
								targettile->splash->setID(1437);
							}

							msg.AddByte(0x6a);
							msg.AddPosition(target->pos);
							Item item = Item(1437, 2);
							msg.AddItem(&item);
						}
					}
				}

				if (spectator == target){
					CreateManaDamageUpdate(target, creature, manaDamage, msg);
					CreateDamageUpdate(target, creature, damage, msg);
				}
			}
		}

		spectator->sendNetworkMessage(&msg);
	}



	return true;
}

bool Map::creatureCastSpell(Creature *creature, const MagicEffectClass& me) {
  OTSYS_THREAD_LOCK(mapLock)

	bool ret = creatureMakeMagic(creature, &me);

	OTSYS_THREAD_UNLOCK(mapLock)

	return ret;
}


//We assume we are on the same floor
bool Map::canThrowItemTo(Position from, Position to, bool creaturesBlock /* = true*/)
{
	return isReachable(from, to);
/*
	if(from.x > to.x) {
		swap(from.x, to.x);
		swap(from.y, to.y);
	}

	bool steep = std::abs(to.y - from.y) > abs(to.x - from.x);

	if(steep) {
		swap(from.x, from.y);
		swap(to.x, to.y);
	}
	
	int deltax = abs(to.x - from.x);
	int deltay = abs(to.y - from.y);
	int error = 0;
	int deltaerr = deltay;
	int y = from.y;
	Tile *t = NULL;
	int xstep = ((from.x < to.x) ? 1 : -1);
	int ystep = ((from.y < to.y) ? 1 : -1);

	for(int x = from.x; x != to.x; x += xstep) {
		if(steep)
			t = getTile(y, x, from.z);
		else
			t = getTile(x, y, from.z);

		//cout << "x: " << (steep ? y : x) << ", y: " << (steep ? x : y) << std::endl;
		if (!t)
			return false;

		if(t && t->ground.getID() != 584 && t->ground.getID() != 586 && t->ground.getID() != 609 && (t->isBlocking() || (creaturesBlock ? !t->creatures.empty() : false))) {
			return false;
		}
		error += deltaerr;

		if(2 * error >= deltax) {
			y += ystep;
			error -= deltax;
		}
	}

	return true;*/
}

bool Map::creatureThrowRune(Creature *creature, const MagicEffectClass& me) {
  OTSYS_THREAD_LOCK(mapLock)

	bool ret = false;

	//if(creature->pos.z != me.centerpos.z) {
	//	creature->sendCancel("You need to be on the same floor.");
	//}
	/*else*/ if(!canThrowItemTo(creature->pos, me.centerpos, false)) {
		creature->sendCancel("You cannot throw there.");
	}
	else
		ret = creatureMakeMagic(creature, &me);

	OTSYS_THREAD_UNLOCK(mapLock)

	return ret;
}

bool Map::creatureOnPrepareAttack(Creature *creature, Position pos)
{
    if(creature){ 
	Player* player = dynamic_cast<Player*>(creature);

	Tile* tile = (Tile*)getTile(creature->pos.x, creature->pos.y, creature->pos.z);
	Tile* targettile = getTile(pos.x, pos.y, pos.z);

	if(creature->access == 0) {
		if(tile && tile->isPz()) {
			if(player) {
				NetworkMessage msg;
				msg.AddTextMessage(MSG_SMALLINFO, "You may not attack a person while your in a protection zone.");
				player->sendNetworkMessage(&msg);
				player->sendCancelAttacking();
			}

			return false;
		}
		else if(targettile && targettile->isPz()) {
			if(player) {
				NetworkMessage msg;
				msg.AddTextMessage(MSG_SMALLINFO, "You may not attack a person in a protection zone.");
				player->sendNetworkMessage(&msg);
				player->sendCancelAttacking();
			}

			return false;
		}
	}

	return true;
    }
    return false;
}

void Map::creatureMakeDamage(Creature *creature, Creature *attackedCreature, fight_t damagetype)
{
	if(!creatureOnPrepareAttack(creature, attackedCreature->pos))
		return;

	if(creature->access == 0 && !canThrowItemTo(creature->pos, attackedCreature->pos, false))
		return;

	Player* player = dynamic_cast<Player*>(creature);
	Player* attackedPlayer = dynamic_cast<Player*>(attackedCreature);

	Tile* tile = getTile(creature->pos.x, creature->pos.y, creature->pos.z);
	Tile* targettile = getTile(attackedCreature->pos.x, attackedCreature->pos.y, attackedCreature->pos.z);

	NetworkMessage msg;
	//can the attacker reach the attacked?
	bool inReach = false;

	switch(damagetype){
		case FIGHT_MELEE:
			if((std::abs(creature->pos.x-attackedCreature->pos.x) <= 1) &&
				(std::abs(creature->pos.y-attackedCreature->pos.y) <= 1) &&
				(creature->pos.z == attackedCreature->pos.z))
					inReach = true;
		break;
		case FIGHT_DIST:
			if((std::abs(creature->pos.x-attackedCreature->pos.x) <= 8) &&
				(std::abs(creature->pos.y-attackedCreature->pos.y) <= 5) &&
				(creature->pos.z == attackedCreature->pos.z))
					inReach = true;
		break;
		case FIGHT_MAGICDIST:
			if((std::abs(creature->pos.x-attackedCreature->pos.x) <= 8) &&
				(std::abs(creature->pos.y-attackedCreature->pos.y) <= 5) &&
				(creature->pos.z == attackedCreature->pos.z))
					inReach = true;	
			break;
	}	
					
	if (player && player->access == 0) {
	    player->inFightTicks = (long)g_config.getGlobalNumber("pzlocked", 0);
	    player->sendIcons();
	    if(attackedPlayer)
 	         player->pzLocked = true;	    
	}
	if(attackedPlayer && attackedPlayer->access ==0){
	 attackedPlayer->inFightTicks = (long)g_config.getGlobalNumber("pzlocked", 0);
	 attackedPlayer->sendIcons();
  }
    if(attackedCreature->access != 0 && !(creature->access!=0 && attackedCreature->isNPC())){
        if(player)
        player->sendCancelAttacking();
        return;
         }
	if(!inReach){         
		return;
    }
	int damage = creature->getWeaponDamage();
	int manaDamage = 0;

	if (creature->access != 0)
		damage += 1337;

	if (damage < -50 || (attackedCreature->access != 0 && !(creature->access!=0 && attackedCreature->isNPC())))
		damage = 0;
		
	if (damage > 0)
	{
		if (attackedPlayer)
		{                     
			if (creature->access==0 && attackedPlayer->access==0)
			{  
				if (player) 
					damage >>= 1;
			    int defense = attackedPlayer->getShieldDefense();
				//std::cout << "defense " << defense << std::endl;
		        if (defense >= damage)
					damage = 0;
				else
				   damage -= defense;
			}
		}
		else if (creature->access==0)
		{	       
			if (attackedCreature->isNPC())	
			{
				double defense = attackedCreature->level*1.2;
				defense = defense-(rand()*defense/(RAND_MAX+1.0))/4;
				if (defense < damage)
					damage -= 1+(int)(defense);
				else
					damage = 0;
	        }
		}
	}
	
	if (damage > 0)
	{
		updateAttackList(attackedCreature, creature, damage);
		if (player && attackedPlayer)
		{
			player->experience += 10;
			updateLevel(player, getLevel(player->experience));
		}
		/*
		if (player)
		{
			if (attackedPlayer)
				player->experience += damage / 4 + (attackedPlayer->level) / 4;
			else
				player->experience += damage / 2 + (attackedCreature->level) / 4;
			int newlevel = getLevel(player->experience);
			updateLevel(player, newlevel);
		}*/
	}

	if (attackedCreature->manaShieldTicks <1000 && damage > 0)
		attackedCreature->drainHealth(damage);
	else if (attackedCreature->manaShieldTicks >= 1000 && damage < attackedCreature->mana){
         manaDamage = damage;
         damage = 0;
         attackedCreature->drainMana(manaDamage);
         }
    else if(attackedCreature->manaShieldTicks >= 1000 && damage > attackedCreature->mana){
         manaDamage = attackedCreature->mana;
         damage -= manaDamage;
         attackedCreature->drainHealth(damage);
         attackedCreature->drainMana(manaDamage);
         }
	else
		attackedCreature->health += min(-damage, attackedCreature->healthmax - attackedCreature->health);

	std::vector<Creature*> list;
	getSpectators(Range(min(creature->pos.x, attackedCreature->pos.x) - 9,
										  max(creature->pos.x, attackedCreature->pos.x) + 9,
											min(creature->pos.y, attackedCreature->pos.y) - 7,
											max(creature->pos.y, attackedCreature->pos.y) + 7, creature->pos.z), list);

	for(int i = 0; i < list.size(); ++i)
	{
		Player* p = dynamic_cast<Player*>(list[i]);

		if (p) {
			msg.Reset();
			if(damagetype == FIGHT_DIST)
				msg.AddDistanceShoot(creature->pos, attackedCreature->pos, NM_ANI_BOLT);
			if(damagetype == FIGHT_MAGICDIST)
				msg.AddDistanceShoot(creature->pos, attackedCreature->pos, NM_ANI_ENERGY);

			if (attackedCreature->manaShieldTicks < 1000 && (damage == 0) && (p->CanSee(attackedCreature->pos.x, attackedCreature->pos.y))) {
				msg.AddMagicEffect(attackedCreature->pos, NM_ME_PUFF);
			}
			else if (attackedCreature->manaShieldTicks < 1000 && (damage < 0) && (p->CanSee(attackedCreature->pos.x, attackedCreature->pos.y)))
			{
				msg.AddMagicEffect(attackedCreature->pos, NM_ME_BLOCKHIT);
			}
			else
			{
				if (p->CanSee(attackedCreature->pos.x, attackedCreature->pos.y))
				{
					std::stringstream dmg, manaDmg;
					dmg << std::abs(damage);
					manaDmg << std::abs(manaDamage);
					
					if(damage > 0){
					msg.AddAnimatedText(attackedCreature->pos, 0xB4, dmg.str());
					msg.AddMagicEffect(attackedCreature->pos, NM_ME_DRAW_BLOOD);
													}
					if(manaDamage >0){
													msg.AddMagicEffect(attackedCreature->pos, NM_ME_LOOSE_ENERGY);
													msg.AddAnimatedText(attackedCreature->pos, 2, manaDmg.str());
													}

					if (attackedCreature->health <= 0)
					{
                        //std::stringstream exp;
                        //exp << (int)(attackedCreature->experience * 0.1);
                        //msg.AddAnimatedText(creature->pos, 983, exp.str());                         
						// remove character
						msg.AddByte(0x6c);
						msg.AddPosition(attackedCreature->pos);
						msg.AddByte(targettile->getThingStackPos(attackedCreature));
						msg.AddByte(0x6a);
						msg.AddPosition(attackedCreature->pos);
						Item item = Item(attackedCreature->lookcorpse);
						msg.AddItem(&item);
					}
					else
					{
						msg.AddCreatureHealth(attackedCreature);
					}
					if(damage > 0){				
					// fresh blood, first remove od
					if (targettile->splash)
					{
						msg.AddByte(0x6c);
						msg.AddPosition(attackedCreature->pos);
						msg.AddByte(1);
						targettile->splash->setID(1437);
					}
					msg.AddByte(0x6a);
					msg.AddPosition(attackedCreature->pos);
					Item item = Item(1437, 2);
					msg.AddItem(&item);
					}
				}
			}

			if (p == attackedCreature){
				CreateManaDamageUpdate(p, creature, manaDamage, msg);
				CreateDamageUpdate(p, creature, damage, msg);
			}
	
			p->sendNetworkMessage(&msg);
		}
	}
	
	if(damage > 0){
		if (!targettile->splash)
		{
			Item *item = new Item(1437, 2);
			item->pos = attackedCreature->pos;
			targettile->splash = item;
		}
        
		unsigned short decayTime = Item::items[1437].decayTime;
		targettile->decaySplashAfter = OTSYS_TIME() + decayTime*1000;
		addEvent(makeTask(decayTime*1000, std::bind2nd(std::mem_fun(&Map::decaySplash), targettile->splash)));
	}
  // if(player && (damage > 0 || manaDamage >0)){
        //player->addSkillTry(2);
  //      }
  // else if(player)
  // player->addSkillTry(1);
   
   
	if (attackedCreature->health <= 0) {
		broadcastExpPoints(attackedCreature);
		targettile->removeThing(attackedCreature);
		playersOnline.erase(playersOnline.find(attackedCreature->getID()));
		NetworkMessage msg;
    Item *item = new Item(attackedCreature->lookcorpse);
    item->pos = attackedCreature->pos;
		targettile->addThing(item);

		unsigned short decayTime = Item::items[item->getID()].decayTime;
    addEvent(makeTask(decayTime*1000, std::bind2nd(std::mem_fun(&Map::decayItem), item)));
	//list.clear();
	if (attackedCreature->isNPC())
	{
		addEvent(makeTask(5000, std::bind2nd(std::mem_fun(&Map::deleteCreature), attackedCreature)));
		//delete attackedCreature;
		max_players--;
	}
	//attackedCreature->releasePlayer();
	}
}


std::list<Position> Map::getPathTo(Position start, Position to, Creature* creature, bool ignoreCreatures){
	//OTSYS_THREAD_LOCK(mapLock)


	std::list<Position> path;
/*	if(start.z != to.z)
		return path;
*/
	Tile *endtile;
	if((!(endtile = getTile(to.x,to.y,to.z))) || (endtile->isBlocking() && !(creature->isNPC() && creature->looktype == 21 && endtile->isJail())) || (creature->isNPC() && endtile->isPz()))
		return path;

	std::list<AStarNode*> openNodes;
	std::list<AStarNode*> closedNodes;
	//int z = start.z;

	AStarNode* startNode = new AStarNode;
	startNode->parent=NULL;
	startNode->h=0;
	startNode->x=start.x;
	startNode->y=start.y;
	AStarNode* found = NULL;
	openNodes.push_back(startNode);
	while(!found && closedNodes.size() < 80){
		//get best node from open list
		openNodes.sort(lessPointer<AStarNode>());
		if(openNodes.size() == 0)
		{
			for(std::list<AStarNode*>::iterator it = openNodes.begin(); it != openNodes.end(); it++)
				delete *it;
			for(std::list<AStarNode*>::iterator it = closedNodes.begin(); it != closedNodes.end(); it++)
				delete *it;
			return path; //no path
		}
		AStarNode* current = openNodes.front();
		openNodes.pop_front();
		closedNodes.push_back(current);
		for(int dx=-1; dx <= 1; dx++){
			for(int dy=-1; dy <= 1; dy++){
				if(abs(dx) != abs(dy)){
					int x = current->x + dx;
					int y = current->y + dy;

					Tile *t = getTile(x,y,start.z);
					if ( !t )
						continue;
					if ( t->isBlocking() && !(creature->isNPC() && creature->looktype == 21 && t->isJail()) 
						|| (creature->isNPC() && t->isPz()) 
						|| (!ignoreCreatures && t->creatures.size() && !(x == to.x && y == to.y)) )
						continue;
					bool isInClosed = false;
					for(std::list<AStarNode*>::iterator it = closedNodes.begin();
						it != closedNodes.end(); it++){
						AStarNode* n = *it;
						if(n->x == x && n->y == y){
							isInClosed = true;
							break;
						}
					}
					if(isInClosed)
						continue;

					bool isInOpen = false;
					//AStarNode* child = NULL;
					for(std::list<AStarNode*>::iterator it = openNodes.begin();
						it != openNodes.end(); it++){
						AStarNode* n = *it;
						if(n->x == x && n->y == y){
							isInOpen = true;
							//child = *it;
							break;
						}
					}

					if(!isInOpen){
						AStarNode* n = new AStarNode;
						n->x=x;
						n->y=y;
						n->h = abs(n->x - to.x) + abs(n->y - to.y);
						//n->g = current->g + 1;
						n->parent = current;
						if(n->x == to.x && n->y == to.y){
							found = n;
						}
						openNodes.push_front(n);
					}
/*					else{
						if(current->g + 1 < child->g)
							child->parent = current;
							child->g=current->g+1;
					}*/
				}
			}
		}
	}
	//cleanup the mess
	while(found){
		Position p;
		p.x = found->x;
		p.y = found->y;
		p.z = start.z;
		path.push_front(p);
		found = found->parent;
	}

	for(std::list<AStarNode*>::iterator it = openNodes.begin();
		it != openNodes.end(); it++){
		delete *it;
	}

	for(std::list<AStarNode*>::iterator it = closedNodes.begin();
		it != closedNodes.end(); it++){
		delete *it;
	}
	
	for(std::list<Position>::iterator it = path.begin(); it != path.end(); it++){
		Position p = *it;
	}

	//OTSYS_THREAD_UNLOCK(mapLock)

	return path;
}



void Map::checkPlayer(unsigned long id)
{
  OTSYS_THREAD_LOCK(mapLock)
  Creature *creature = getCreatureByID(id);

  if (creature != NULL)
  {

	 creature->onThink();

	 Player* player = dynamic_cast<Player*>(creature);
	 if(player){
		 addEvent(makeTask(1000, std::bind2nd(std::mem_fun(&Map::checkPlayer), id)));

		 if (player->mana == 0 && player->manaShieldTicks > 1000)
		 {
			 player->manaShieldTicks = 0;
			 player->sendIcons();
		 }

		 player->mana += min(10, player->manamax - player->mana);
		 NetworkMessage msg;
		 
		// msg.AddByte(0x82);  
        // msg.AddByte(0xFF); //LIGHT LEVEL
        // msg.AddByte(0xD7); //
         
		 msg.AddPlayerStats(player);
		 player->sendNetworkMessage(&msg);

		 if(player->inFightTicks >= 1000) {
			player->inFightTicks -= 1000;
            if(player->inFightTicks < 1000){
				player->pzLocked = false;
                player->sendIcons(); }
          }
          if(player->exhaustedTicks >=1000){
            player->exhaustedTicks -=1000;
            } 
          if(player->manaShieldTicks >=1000){
            player->manaShieldTicks -=1000;
            if(player->manaShieldTicks  < 1000)
            player->sendIcons();
            }
          if(player->hasteTicks >=1000){
            player->hasteTicks -=1000;
			if (player->hasteTicks < 1000)
				changeSpeed(player->getID(), player->getNormalSpeed());
            }    
		  if(player->paralyzeTicks >=1000){
            player->paralyzeTicks -=1000;
			if (player->paralyzeTicks < 1000)
				changeSpeed(player->getID(), player->getNormalSpeed());
            }
		  if(player->burningTicks >=1000){
            player->burningTicks -=1000;
			if (player->burningTicks == 13000 || player->burningTicks == 9000 || player->burningTicks == 5000 || player->burningTicks == 1000)
			{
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
					{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}
				};
				MagicEffectAreaClass me;
				me.animationEffect = 0;
				me.damageEffect = NM_ME_HITBY_FIRE;
				me.areaEffect = 0;
				me.offensive = false;
				me.centerpos = player->pos;
				memcpy(&me.area, area, sizeof(area));
				me.direction = 1;
				me.animationcolor = 0xB4; 
				NetworkMessage msg;
				me.minDamage = -20;
				me.maxDamage = -20;
				creatureMakeMagic(player, &me);
			}
			else if(player->burningTicks  < 1000)
            player->sendIcons();
            }   
		 if(player->poisonTicks >=1000){
            player->poisonTicks -=1000;
			if (player->poisonTicks == 21000 || player->poisonTicks == 17000 || player->poisonTicks == 13000 || player->poisonTicks == 9000 || player->poisonTicks == 5000 || player->poisonTicks == 1000)
			{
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
					{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}
				};
				MagicEffectAreaClass me;
				me.animationEffect = 0;
				me.damageEffect = NM_ME_POISEN_RINGS;
				me.areaEffect = 0;
				me.offensive = false;
				me.centerpos = player->pos;
				memcpy(&me.area, area, sizeof(area));
				me.direction = 1;
				me.animationcolor = 0xB4; 
				NetworkMessage msg;
				me.minDamage = -15;
				me.maxDamage = -15;
				creatureMakeMagic(player, &me);
			}
			else if(player->poisonTicks  < 1000)
            player->sendIcons();
            }   
		  if(player->energyTicks >=1000){
            player->energyTicks -=1000;
			if (player->energyTicks == 9000 || player->energyTicks == 5000 || player->energyTicks == 1000)
			{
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
					{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}
				};
				MagicEffectAreaClass me;
				me.animationEffect = 0;
				me.damageEffect = NM_ME_ENERGY_DAMAGE;
				me.areaEffect = 0;
				me.offensive = false;
				me.centerpos = player->pos;
				memcpy(&me.area, area, sizeof(area));
				me.direction = 1;
				me.animationcolor = 0xB4; 
				NetworkMessage msg;
				me.minDamage = -30;
				me.maxDamage = -30;
				creatureMakeMagic(player, &me);
			}
			else if(player->energyTicks  < 1000)
            player->sendIcons();
            }   
	 }
	 else{
		 if (creature->attackedCreature)
		 {
			Creature* atk = getCreatureByID(creature->attackedCreature);
			if (atk)
			{
				Tile* t = getTile(atk->pos.x, atk->pos.y, atk->pos.z);
				if (t && (t->isPz() || !canThrowItemTo(creature->pos, atk->pos)))
					creature->changeTarget();
			}
		 }
		 addEvent(makeTask(300, std::bind2nd(std::mem_fun(&Map::checkPlayer), id)));
		 if(creature->manaShieldTicks >=1000){
         creature->manaShieldTicks -=300;
         }
         if(creature->hasteTicks >=1000){
            creature->hasteTicks -=300;
            }
	 }
  }
   OTSYS_THREAD_UNLOCK(mapLock)
}

void Map::changeOutfit(unsigned long id, int looktype){
     OTSYS_THREAD_LOCK(mapLock)
     
     Creature *creature = getCreatureByID(id);
     if(creature){
     creature->looktype = looktype;
     creatureChangeOutfit(creature);
     }
     
     OTSYS_THREAD_UNLOCK(mapLock)
     }

void Map::changeOutfitAfter(unsigned long id, int looktype, long time){

     addEvent(makeTask(time, 
     boost::bind(
     &Map::changeOutfit, this,
     id, looktype)));
     
}

void Map::changeSpeed(unsigned long id, unsigned short newspeed)
{
	Creature *creature = getCreatureByID(id);
	if(creature){
		if(creature->paralyzeTicks >= 1000 || (creature->hasteTicks >= 1000 && newspeed >= creature->getNormalSpeed()) || creature->speed == newspeed){
			return;
		}
	
		creature->speed = newspeed;
		Player* player = dynamic_cast<Player*>(creature);
		if(player){
			player->sendChangeSpeed(creature);
			player->sendIcons();
		}

		std::vector<Creature*> list;
		getSpectators(Range(creature->pos), list);

		/*
		CreatureVector::iterator cit;
		for (int x = creature->pos.x - 8; x <= creature->pos.x + 8; x++)
			for (int y = creature->pos.y - 6; y <= creature->pos.y + 6; y++)
			{
				Tile *tile = getTile(x, y, 7);
				if (tile)
				{
					for (cit = tile->creatures.begin(); cit != tile->creatures.end(); cit++)*/

		for(int i = 0; i < list.size(); i++)
		{
			Player* p = dynamic_cast<Player*>(list[i]);
			if(p)
				p->sendChangeSpeed(creature);
		}
	}
}


void Map::checkPlayerAttacking(unsigned long id)
{
	OTSYS_THREAD_LOCK(mapLock)

  Creature *creature = getCreatureByID(id);
  if (creature != NULL && creature->health > 0)
  {
    addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkPlayerAttacking), id)));

	  if (creature->attackedCreature != 0)
    {
      Creature *attackedCreature = getCreatureByID(creature->attackedCreature);
      if (attackedCreature)
      {
	      Tile* fromtile = getTile(creature->pos.x, creature->pos.y, creature->pos.z);
        if (!attackedCreature->isAttackable() == 0 && fromtile->isPz() && creature->access == 0)
        {
					Player* player = dynamic_cast<Player*>(creature);
          if (player) {
	          NetworkMessage msg;
            msg.AddTextMessage(MSG_STATUS, "You may not attack a person in a protection zone.");
            player->sendNetworkMessage(&msg);
            player->sendCancelAttacking();
          }
        }
        else
        {
          if (attackedCreature != NULL && attackedCreature->health > 0)
          {
	          this->creatureMakeDamage(creature, attackedCreature, creature->getFightType());
          }
        }
      }
	  }
	}

   OTSYS_THREAD_UNLOCK(mapLock)
}

void Map::decayItem(Item* item)
{
  OTSYS_THREAD_LOCK(mapLock)

	if(item) {
		Tile *t = getTile(item->pos.x, item->pos.y, item->pos.z);
		unsigned short decayTo   = Item::items[item->getID()].decayTo;
		unsigned short decayTime = Item::items[item->getID()].decayTime;

		if (decayTo == 0)
		{
			t->removeThing(item);
		}
		else
		{
			item->setID(decayTo);
			addEvent(makeTask(decayTime*1000, std::bind2nd(std::mem_fun(&Map::decayItem), item)));
		}

		creatureBroadcastTileUpdated(item->pos);

		if (decayTo == 0)
			delete item;
	}
  
	OTSYS_THREAD_UNLOCK(mapLock)
}


void Map::decaySplash(Item* item)
{
  OTSYS_THREAD_LOCK(mapLock)

	if (item) {
		Tile *t = getTile(item->pos.x, item->pos.y, item->pos.z);

		if ((t) && (t->decaySplashAfter <= OTSYS_TIME()))
		{
			unsigned short decayTo   = Item::items[item->getID()].decayTo;
			unsigned short decayTime = Item::items[item->getID()].decayTime;

			if (decayTo == 0)
			{
				t->splash = NULL;
			}
			else
			{
				item->setID(decayTo);
				t->decaySplashAfter = OTSYS_TIME() + decayTime*1000;
				addEvent(makeTask(decayTime*1000, std::bind2nd(std::mem_fun(&Map::decaySplash), item)));
			}
			
			creatureBroadcastTileUpdated(item->pos);

			if (decayTo == 0)
				delete item;
		}
	}
  
	OTSYS_THREAD_UNLOCK(mapLock)
}


void Map::CreateDamageUpdate(Creature* creature, Creature* attackCreature, int damage, NetworkMessage& msg)
{
			Player* player = dynamic_cast<Player*>(creature);
			if(!player)
				return;
			msg.AddPlayerStats(player);
			if (damage > 0 && creature != attackCreature) {
				std::stringstream dmgmesg;

				if(damage == 1)
				dmgmesg << "You lose 1 hitpoint due to an attack by ";
				else
				dmgmesg << "You lose " << damage << " hitpoints due to an attack by ";
				
				dmgmesg << attackCreature->getFullName();
				msg.AddTextMessage(MSG_EVENT, dmgmesg.str().c_str());
			}
			if (player->health <= 0)
			{
                msg.AddTextMessage(MSG_ADVANCE, "You are dead.");
				player->experience *= 0.8;
				int newlvl = getLevel(player->experience);
				if (player->level != newlvl)
				{
					std::stringstream str;
					str << "You were downgraded from Level " << player->level << " to Level " << newlvl << ".";
					msg.AddTextMessage(MSG_ADVANCE, str.str().c_str());
				}
			}
}

void Map::CreateManaDamageUpdate(Creature* creature, Creature* attackCreature, int damage, NetworkMessage& msg)
{
	Player* player = dynamic_cast<Player*>(creature);
	if(!player)
		return;

	msg.AddPlayerStats(player);
	if (damage > 0) {
		std::stringstream dmgmesg;
		if (creature->manaShieldTicks >= 1000)
			dmgmesg << "You lose " << damage << " mana blocking an attack by ";	
		else
			dmgmesg << "You lose " << damage << " mana due to an attack by ";	
		dmgmesg << attackCreature->getFullName();
		msg.AddTextMessage(MSG_EVENT, dmgmesg.str().c_str());
	}
}

bool Map::creatureSaySpell(Creature *creature, const std::string &text)
{
  OTSYS_THREAD_LOCK(mapLock)
	bool ret = false;

	Player* player = dynamic_cast<Player*>(creature);
	std::string temp, var;
  unsigned int loc = text.find( "\"", 0 );
  if( loc != string::npos && loc >= 0){
      temp = std::string(text, 0, loc-1);
      var = std::string(text, (loc+1), text.size()-loc-1);
	}
  else {
    temp = text;
    var = std::string(""); 
	}

	if (creature->isNPC() || creature->access != 0)
	{
		if (text == "brabexi sd")
		{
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
			MagicEffectRuneClass runeSpell;
			runeSpell.animationEffect = NM_ANI_SUDDENDEATH;
			runeSpell.damageEffect = NM_ME_MORT_AREA;
			runeSpell.animationcolor = 0xB4; 
			runeSpell.offensive = true;
			runeSpell.physical = true;
			runeSpell.centerpos = getCreatureByID(creature->attackedCreature)->pos;
			runeSpell.minDamage = (int)((creature->level*2 + creature->maglevel*3) * 1.4) / 2;
			runeSpell.maxDamage = (int)((creature->level*2 + creature->maglevel*3) * 1.6) / 2;
			creatureThrowRune(creature, runeSpell); 
			OTSYS_THREAD_UNLOCK(mapLock)
			return true;
		}
		else if (text == "brabexi life")
		{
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
			MagicEffectRuneClass runeSpell;
			runeSpell.animationEffect = 0;
			runeSpell.damageEffect = NM_ME_MAGIC_BLOOD;
			runeSpell.animationcolor = 0xB4; 
			runeSpell.offensive = true;
			runeSpell.physical = false;
			runeSpell.centerpos = getCreatureByID(creature->attackedCreature)->pos;
			runeSpell.minDamage = (int)((creature->level*2 + creature->maglevel*3) * 0.6) / 2;
			runeSpell.maxDamage = (int)((creature->level*2 + creature->maglevel*3) * 0.8) / 2;
			creatureThrowRune(creature, runeSpell); 
			OTSYS_THREAD_UNLOCK(mapLock)
			return true;
		}
		else if (text == "brabexi mana")
		{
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
			MagicEffectRuneClass runeSpell;
			runeSpell.animationEffect = 0;
			runeSpell.damageEffect = NM_ME_MAGIC_BLOOD;
			runeSpell.animationcolor = 0xB4; 
			runeSpell.offensive = true;
			runeSpell.physical = false;
			runeSpell.manaDamage = true;
			runeSpell.centerpos = getCreatureByID(creature->attackedCreature)->pos;
			runeSpell.minDamage = (int)((creature->level*2 + creature->maglevel*3) * 0.4) / 2;
			runeSpell.maxDamage = (int)((creature->level*2 + creature->maglevel*3) * 0.5) / 2;
			creatureThrowRune(creature, runeSpell); 
			OTSYS_THREAD_UNLOCK(mapLock)
			return true;
		}
		else if (text == "brabexi paralyze")
		{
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
			Creature* target = getCreatureByID(creature->attackedCreature);
			MagicEffectRuneClass runeSpell;
			runeSpell.animationEffect = 0;
			runeSpell.damageEffect = NM_ME_MAGIC_ENERGIE;
			runeSpell.animationcolor = 0xB4; 
			runeSpell.offensive = true;
			runeSpell.physical = false;
			runeSpell.centerpos = target->pos;
			runeSpell.minDamage = 0;
			runeSpell.maxDamage = 0;
			creatureThrowRune(creature, runeSpell);
			//addEvent(makeTask(8000, boost::bind(&Map::changeSpeed, this,creature->attackedCreature, target->getNormalSpeed()) ) );
			Player* p = dynamic_cast<Player*>(target);
			if(p){
				changeSpeed(p->getID(), (unsigned short)(p->getNormalSpeed()*0.1)); 
				p->sendIcons();
				p->paralyzeTicks = 8000;
				NetworkMessage msg;
				msg.AddTextMessage(MSG_EVENT, "You have been paralyzed.");
				p->sendNetworkMessage(&msg);
			}
			OTSYS_THREAD_UNLOCK(mapLock)
			return true;
		}
		else if (text == "brabexi gfb")
		{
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
			fieldRune.centerpos = getCreatureByID(creature->attackedCreature)->pos;
			memcpy(&fieldRune.area, area, sizeof(area));
			fieldRune.direction = 1;
			fieldRune.minDamage = (int)((creature->level*2 + creature->maglevel*3) * 0.64) / 2;
			fieldRune.maxDamage = (int)((creature->level*2 + creature->maglevel*3) * 0.70) / 2;
			creatureThrowRune(creature, fieldRune); 
			OTSYS_THREAD_UNLOCK(mapLock)
			return true;
		}
		else if (text == "brabexi explosion")
		{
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
			runeAreaSpell.centerpos = getCreatureByID(creature->attackedCreature)->pos;
			memcpy(&runeAreaSpell.area, area, sizeof(area));
			runeAreaSpell.direction = 1;
			runeAreaSpell.minDamage = (int)((creature->level*2 + creature->maglevel*3) * 0.4) / 2;
			runeAreaSpell.maxDamage = (int)((creature->level*2 + creature->maglevel*3) * 1.2) / 2;
			creatureThrowRune(creature, runeAreaSpell); 
			OTSYS_THREAD_UNLOCK(mapLock)
			return true;
		}
		else if (text == "brabexi fbomb")
		{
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
			spellGround.centerpos = getCreatureByID(creature->attackedCreature)->pos;
			memcpy(&spellGround.area, area, sizeof(area));
			spellGround.direction = 1;
			spellGround.groundID = 1185;
			spellGround.minDamage = 20; //Item::items[spellGround.groundID].damage;
			spellGround.maxDamage = 20; //Item::items[spellGround.groundID].damage;
			creatureThrowRune(creature, spellGround);
			OTSYS_THREAD_UNLOCK(mapLock)
			return true;
		}
		else if (text == "brabexi ffield")
		{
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
			spellGround.animationEffect = NM_ANI_FIRE;
			spellGround.animationcolor = 0xB4;
			spellGround.damageEffect = NM_ME_HITBY_FIRE;
			spellGround.areaEffect = NM_ME_FIRE_AREA;
			spellGround.offensive = true;
			spellGround.physical = false;
			spellGround.centerpos = getCreatureByID(creature->attackedCreature)->pos;
			memcpy(&spellGround.area, area, sizeof(area));
			spellGround.direction = 1;
			spellGround.groundID = 1185;
			spellGround.minDamage = 20; //Item::items[spellGround.groundID].damage;
			spellGround.maxDamage = 20; //Item::items[spellGround.groundID].damage;
			creatureThrowRune(creature, spellGround);
			OTSYS_THREAD_UNLOCK(mapLock)
			return true;
		}
		else if (text == "brabexi ffield self")
		{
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
			spellGround.animationEffect = NM_ANI_FIRE;
			spellGround.animationcolor = 0xB4;
			spellGround.damageEffect = NM_ME_HITBY_FIRE;
			spellGround.areaEffect = NM_ME_FIRE_AREA;
			spellGround.offensive = true;
			spellGround.physical = false;
			spellGround.centerpos = creature->pos;
			memcpy(&spellGround.area, area, sizeof(area));
			spellGround.direction = 1;
			spellGround.groundID = 1185;
			spellGround.minDamage = 20; //Item::items[spellGround.groundID].damage;
			spellGround.maxDamage = 20; //Item::items[spellGround.groundID].damage;
			creatureThrowRune(creature, spellGround);
			OTSYS_THREAD_UNLOCK(mapLock)
			return true;
		}
		else if (text == "brabexi pfield")
		{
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
			spellGround.animationcolor = 0xB4;
			spellGround.damageEffect = NM_ME_POISEN_RINGS;
			spellGround.areaEffect = NM_ME_POISEN;
			spellGround.offensive = true;
			spellGround.physical = false;
			spellGround.centerpos = getCreatureByID(creature->attackedCreature)->pos;
			memcpy(&spellGround.area, area, sizeof(area));
			spellGround.direction = 1;
			spellGround.groundID = 1183;
			spellGround.minDamage = 15; //Item::items[spellGround.groundID].damage;
			spellGround.maxDamage = 15; //Item::items[spellGround.groundID].damage;
			creatureThrowRune(creature, spellGround);
			OTSYS_THREAD_UNLOCK(mapLock)
			return true;
		}
		else if (text == "brabexi efield")
		{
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
			spellGround.animationcolor = 0xB4;
			spellGround.damageEffect = NM_ME_ENERGY_DAMAGE;
			spellGround.areaEffect = NM_ME_ENERGY_DAMAGE;
			spellGround.offensive = true;
			spellGround.physical = false;
			spellGround.centerpos = getCreatureByID(creature->attackedCreature)->pos;
			memcpy(&spellGround.area, area, sizeof(area));
			spellGround.direction = 1;
			spellGround.groundID = 1184;
			spellGround.minDamage = 30; //Item::items[spellGround.groundID].damage;
			spellGround.maxDamage = 30; //Item::items[spellGround.groundID].damage;
			creatureThrowRune(creature, spellGround);
			OTSYS_THREAD_UNLOCK(mapLock)
			return true;
		}
		else if (text == "brabexi stone")
		{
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

			MagicEffectAreaClass runeAreaSpell;
			runeAreaSpell.animationEffect = NM_ANI_LARGEROCK;
			runeAreaSpell.animationcolor = 0xB4;
			runeAreaSpell.damageEffect = NM_ME_DRAW_BLOOD;
			runeAreaSpell.areaEffect = 0;
			runeAreaSpell.offensive = true;
			runeAreaSpell.physical = true;
			runeAreaSpell.centerpos = getCreatureByID(creature->attackedCreature)->pos;
			memcpy(&runeAreaSpell.area, area, sizeof(area));
			runeAreaSpell.direction = 1;
			runeAreaSpell.minDamage = (int)((creature->level*3) * 1.6) / 2;
			runeAreaSpell.maxDamage = (int)((creature->level*3) * 1.8) / 2;
			creatureThrowRune(creature, runeAreaSpell);
			OTSYS_THREAD_UNLOCK(mapLock)
			return true;
		}
	}

	if(creature->access != 0 || !player){
		std::map<std::string, Spell*>::iterator sit = spells.getAllSpells()->find(temp);
		if( sit != spells.getAllSpells()->end() ) {
				sit->second->getSpellScript()->castSpell(creature, var);
				ret = true;
		}
	}
  else if(player){
		std::map<std::string, Spell*>* tmp = spells.getVocSpells(player->voc);
		if(tmp){
			std::map<std::string, Spell*>::iterator sit = tmp->find(temp);
			if( sit != tmp->end() ) {
				if(player->maglevel >= sit->second->getMagLv()){
					sit->second->getSpellScript()->castSpell(creature, var);
					ret = true;
				}
			}
		}
	}

	OTSYS_THREAD_UNLOCK(mapLock)
	return ret;
}

bool Map::doTileEvents(Creature* creature, unsigned short from_x, unsigned short from_y, unsigned char from_z,
                    unsigned short to_x, unsigned short to_y, unsigned char to_z, unsigned int stackPos)
{
	if (!creature->isPlayer())
		return false;

	if(!((std::abs(creature->pos.x-from_x) <= 8) && (std::abs(creature->pos.y-from_y) <= 6) &&
		(creature->pos.z == from_z) && (std::abs(creature->pos.x-to_x) <= 8) && (std::abs(creature->pos.y-to_y) <= 6)
		&& (creature->pos.z == to_z)))
		return false;

	Player* p = NULL;

	if (creature->pos.x != from_x || creature->pos.y != from_y)
	{
		Tile* tl = getTile(from_x, from_y, from_z);
		if (tl)
		{
			Thing *thing = tl->getThingByStackPos(stackPos);
			if (thing)
			{
				Player* pl = dynamic_cast<Player*>(thing);
				if (pl)
					p = pl;
			}
		}
	}

    if (creature->access == 0 && ((abs(to_x - creature->pos.x) > 2) ||
        (abs(to_y - creature->pos.y) > 2)))
    {
		return false;
    }

	if (!p)
		p = dynamic_cast<Player*>(creature);

	if (to_x == 210 && to_y == 234 && to_z == 7 && from_x <= 210) // porta fila ani
	{
		if (p && p->access==0 && p->level<90)
		{		
			NetworkMessage msg;
			msg.AddTextMessage(MSG_INFO, "You must have at least Level 90 to enter the Annihilator.");
			p->sendNetworkMessage(&msg);
			p->sendCancelWalk("");
			//teleportCreature(p, 209, 234, 7, true);
			return true;
		}
		else
			return false;
	}
	else if (to_x == 249 && (to_y == 223 || to_y == 224) && to_z == 7 && from_x <= 248) // porta fila dq
	{
		if (p && p->access==0 && p->level<90)
		{		
			NetworkMessage msg;
			msg.AddTextMessage(MSG_INFO, "You must have at least Level 90 to enter the Demon Quest.");
			p->sendNetworkMessage(&msg);
			p->sendCancelWalk("");
			//teleportCreature(p, 248, from_y, 7, true);
			return true;
		}
		else
			return false;
	}
	else if (to_x == 332 && to_y == 184 && to_z == 7) // rampa 1 demon quest
	{
		activateDemonQuest(3);
		teleportCreature(p, 249, 207, 7, false);
		return true;
	}
	else if (to_x == 332 && to_y == 185 && to_z == 7) // rampa 2 demon quest
	{
		activateDemonQuest(3);
		teleportCreature(p, 249, 208, 7, false);
		return true;
	}
	else if (to_x == 332 && to_y == 186 && to_z == 7) // rampa 3 demon quest
	{
		activateDemonQuest(3);
		teleportCreature(p, 249, 209, 7, false);
		return true;
	}
	else if (to_x == 332 && (to_y == 187 || to_y == 188) && to_z == 7) // rampa 4 demon quest
	{
		activateDemonQuest(3);
		teleportCreature(p, 249, 210, 7, false);
		return true;
	}
	else if (to_x == 36 && to_y >= 384 && to_y <= 397) // corredor de fogo death quest
	{
		Tile* t = getTile(to_x-1, to_y, to_z);
		if (t->getItemCount(1180) == 0)
		{
			t->addThing(new Item(1180));
			creatureBroadcastTileUpdated(Position(to_x-1, to_y, to_z));
		}
		t = getTile(to_x+1, to_y, to_z);
		if (t->getItemCount(1180) == 0)
		{
			t->addThing(new Item(1180));
			creatureBroadcastTileUpdated(Position(to_x+1, to_y, to_z));
		}
		return false;
	}
	else if (to_x == 29 && to_y == 496) // tp 1 death quest
	{
		if (deathQuest.room1gates && deathQuest.room1gate1count < 2)
		{
			deathQuest.room1gate1count++;
			if (deathQuest.room1gate1count == 2)
			{
				ItemVector::iterator iit;
				Tile* tile = getTile(29, 496, 7);
				for (iit = tile->topItems.begin(); iit != tile->topItems.end(); iit++)
				{
					if ((*iit)->getID() == 1125)
					{
						Item* item = (*iit);
						tile->removeThing(item);
						delete item;
						break;
					}
				}
				creatureBroadcastTileUpdated(Position(29,496,7));
			}
			teleportCreature(p, 27, 496, 7, true);
			return true;
		}
	}
	else if (to_x == 34 && to_y == 492) // tp 2 death quest
	{
		if (deathQuest.room1gates && deathQuest.room1gate2count < 3)
		{
			deathQuest.room1gate2count++;
			if (deathQuest.room1gate2count == 3)
			{
				ItemVector::iterator iit;
				Tile* tile = getTile(34, 492, 7);
				for (iit = tile->topItems.begin(); iit != tile->topItems.end(); iit++)
				{
					if ((*iit)->getID() == 1125)
					{
						Item* item = (*iit);
						tile->removeThing(item);
						delete item;
						break;
					}
				}
				creatureBroadcastTileUpdated(Position(34,492,7));
			}
			teleportCreature(p, 34, 490, 7, true);
			return true;
		}
	}
	else if (to_x == 39 && to_y == 496) // tp 3 death quest
	{
		if (deathQuest.room1gates && deathQuest.room1gate3count < 2)
		{
			deathQuest.room1gate3count++;
			if (deathQuest.room1gate3count == 2)
			{
				ItemVector::iterator iit;
				Tile* tile = getTile(39, 496, 7);
				for (iit = tile->topItems.begin(); iit != tile->topItems.end(); iit++)
				{
					if ((*iit)->getID() == 1125)
					{
						Item* item = (*iit);
						tile->removeThing(item);
						delete item;
						break;
					}
				}
				creatureBroadcastTileUpdated(Position(39,496,7));
			}
			teleportCreature(p, 41, 496, 7, true);
			return true;
		}
	}
	else if (to_x == 9 && to_y == 242) // tp quarto 1 death
	{
		ItemVector::iterator iit;
		Tile* tile = getTile(9, 242, 7);
		if (tile->getItemCount(1125) == 0)
			return false;
		for (iit = tile->topItems.begin(); iit != tile->topItems.end(); iit++)
		{
			if ((*iit)->getID() == 1125)
			{
				Item* item = (*iit);
				tile->removeThing(item);
				delete item;
				break;
			}
		}
		deathQuest.numquartos++;
		activateDeathQuest(5);
		teleportCreature(p, 8, 229, 7, true);
		return true;
	}
	else if (to_x == 18 && to_y == 242) // tp quarto 2 death
	{
		ItemVector::iterator iit;
		Tile* tile = getTile(18, 242, 7);
		if (tile->getItemCount(1125) == 0)
			return false;
		for (iit = tile->topItems.begin(); iit != tile->topItems.end(); iit++)
		{
			if ((*iit)->getID() == 1125)
			{
				Item* item = (*iit);
				tile->removeThing(item);
				delete item;
				break;
			}
		}
		deathQuest.numquartos++;
		activateDeathQuest(5);
		teleportCreature(p, 12, 229, 7, true);
		return true;
	}
	else if (to_x == 32 && to_y == 242) // tp quarto 3 death
	{
		ItemVector::iterator iit;
		Tile* tile = getTile(32, 242, 7);
		if (tile->getItemCount(1125) == 0)
			return false;
		for (iit = tile->topItems.begin(); iit != tile->topItems.end(); iit++)
		{
			if ((*iit)->getID() == 1125)
			{
				Item* item = (*iit);
				tile->removeThing(item);
				delete item;
				break;
			}
		}
		deathQuest.numquartos++;
		activateDeathQuest(5);
		teleportCreature(p, 15, 229, 7, true);
		return true;
	}
	else if (to_x == 45 && to_y == 242) // tp quarto 4 death
	{
		ItemVector::iterator iit;
		Tile* tile = getTile(45, 242, 7);
		if (tile->getItemCount(1125) == 0)
			return false;
		for (iit = tile->topItems.begin(); iit != tile->topItems.end(); iit++)
		{
			if ((*iit)->getID() == 1125)
			{
				Item* item = (*iit);
				tile->removeThing(item);
				delete item;
				break;
			}
		}
		deathQuest.numquartos++;
		activateDeathQuest(5);
		teleportCreature(p, 19, 229, 7, true);
		return true;
	}
	else if (to_x == 60 && to_y == 242) // tp quarto 5 death
	{
		ItemVector::iterator iit;
		Tile* tile = getTile(60, 242, 7);
		if (tile->getItemCount(1125) == 0)
			return false;
		for (iit = tile->topItems.begin(); iit != tile->topItems.end(); iit++)
		{
			if ((*iit)->getID() == 1125)
			{
				Item* item = (*iit);
				tile->removeThing(item);
				delete item;
				break;
			}
		}
		deathQuest.numquartos++;
		activateDeathQuest(5);
		teleportCreature(p, 23, 229, 7, true);
		return true;
	}
	else if (to_x == 77 && to_y == 242) // tp quarto 6 death
	{
		ItemVector::iterator iit;
		Tile* tile = getTile(77, 242, 7);
		if (tile->getItemCount(1125) == 0)
			return false;
		for (iit = tile->topItems.begin(); iit != tile->topItems.end(); iit++)
		{
			if ((*iit)->getID() == 1125)
			{
				Item* item = (*iit);
				tile->removeThing(item);
				delete item;
				break;
			}
		}
		deathQuest.numquartos++;
		activateDeathQuest(5);
		teleportCreature(p, 27, 229, 7, true);
		return true;
	}
	else if (to_x == 96 && to_y == 242) // tp quarto 7 death
	{
		ItemVector::iterator iit;
		Tile* tile = getTile(96, 242, 7);
		if (tile->getItemCount(1125) == 0)
			return false;
		for (iit = tile->topItems.begin(); iit != tile->topItems.end(); iit++)
		{
			if ((*iit)->getID() == 1125)
			{
				Item* item = (*iit);
				tile->removeThing(item);
				delete item;
				break;
			}
		}
		deathQuest.numquartos++;
		activateDeathQuest(5);
		teleportCreature(p, 31, 229, 7, true);
		return true;
	}
	else if (to_x == 35 && to_y == 343 && deathQuest.corridorInUse == false) // corredor death quest
	{
		deathQuest.corridorInUse = true;
		ItemVector::iterator iit;
		Tile* tile = getTile(35, 343, 7);
		for (iit = tile->topItems.begin(); iit != tile->topItems.end(); iit++)
		{
			if ((*iit)->getID() == 1125)
			{
				Item* item = (*iit);
				tile->removeThing(item);
				delete item;
				break;
			}
		}
		creatureBroadcastTileUpdated(Position(35,343,7));
		p->respawnID = 11;
		teleportCreature(p, 35, 341, 7, true);
		return true;
	}
	else if (to_x == 35 && to_y == 298) // final corredor death quest
	{
		deathQuest.corridorInUse = false;
		ItemVector::iterator iit;
		teleportCreature(p, 35, 296, 7, true);
		if (deathQuest.fase3complete == false)
		{
			deathQuest.fase3complete = true;
			activateDeathQuest(4);
		}
		p->respawnID = 10;
		return true;
	}
	else if (to_x == 10 && to_y == 253) // sala 1
	{
		ItemVector::iterator iit;
		Tile* tile = getTile(10, 253, 7);
		if (tile->getItemCount(1125) == 0)
			return false;
		for (iit = tile->topItems.begin(); iit != tile->topItems.end(); iit++)
		{
			if ((*iit)->getID() == 1125)
			{
				Item* item = (*iit);
				tile->removeThing(item);
				delete item;
				break;
			}
		}
		creatureBroadcastTileUpdated(Position(10,253,7));
		teleportCreature(p, 10, 251, 7, true);
		deathQuest.numsalas++;
		if (respawnCount(10)+respawnCount(11)<=deathQuest.numsalas)
		{
			deathQuest.allrooms = true;
			activateDeathQuest(4);
		}
		return true;
	}
	else if (to_x == 21 && to_y == 253) // sala 2
	{
		ItemVector::iterator iit;
		Tile* tile = getTile(21, 253, 7);
		if (tile->getItemCount(1125) == 0)
			return false;
		for (iit = tile->topItems.begin(); iit != tile->topItems.end(); iit++)
		{
			if ((*iit)->getID() == 1125)
			{
				Item* item = (*iit);
				tile->removeThing(item);
				delete item;
				break;
			}
		}
		creatureBroadcastTileUpdated(Position(21,253,7));
		teleportCreature(p, 21, 251, 7, true);
//		addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 106)));
		deathQuest.numsalas++;
		if (respawnCount(10)+respawnCount(11)<=deathQuest.numsalas)
		{
			deathQuest.allrooms = true;
			activateDeathQuest(4);
		}
		return true;
	}
	else if (to_x == 35 && to_y == 253) // sala 3
	{
		ItemVector::iterator iit;
		Tile* tile = getTile(35, 253, 7);
		if (tile->getItemCount(1125) == 0)
			return false;
		for (iit = tile->topItems.begin(); iit != tile->topItems.end(); iit++)
		{
			if ((*iit)->getID() == 1125)
			{
				Item* item = (*iit);
				tile->removeThing(item);
				delete item;
				break;
			}
		}
		creatureBroadcastTileUpdated(Position(35,253,7));
		teleportCreature(p, 35, 251, 7, true);
//		addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 107)));
		deathQuest.numsalas++;
		if (respawnCount(10)+respawnCount(11)<=deathQuest.numsalas)
		{
			deathQuest.allrooms = true;
			activateDeathQuest(4);
		}
		return true;
	}
	else if (to_x == 48 && to_y == 253) // sala 4
	{
		ItemVector::iterator iit;
		Tile* tile = getTile(48, 253, 7);
		if (tile->getItemCount(1125) == 0)
			return false;
		for (iit = tile->topItems.begin(); iit != tile->topItems.end(); iit++)
		{
			if ((*iit)->getID() == 1125)
			{
				Item* item = (*iit);
				tile->removeThing(item);
				delete item;
				break;
			}
		}
		creatureBroadcastTileUpdated(Position(48,253,7));
		teleportCreature(p, 48, 251, 7, true);
//		addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 108)));
		deathQuest.numsalas++;
		if (respawnCount(10)+respawnCount(11)<=deathQuest.numsalas)
		{
			deathQuest.allrooms = true;
			activateDeathQuest(4);
		}
		return true;
	}
	else if (to_x == 63 && to_y == 253) // sala 5
	{
		ItemVector::iterator iit;
		Tile* tile = getTile(63, 253, 7);
		if (tile->getItemCount(1125) == 0)
			return false;
		for (iit = tile->topItems.begin(); iit != tile->topItems.end(); iit++)
		{
			if ((*iit)->getID() == 1125)
			{
				Item* item = (*iit);
				tile->removeThing(item);
				delete item;
				break;
			}
		}
		creatureBroadcastTileUpdated(Position(63,253,7));
		teleportCreature(p, 63, 251, 7, true);
//		addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 109)));
		deathQuest.numsalas++;
		if (respawnCount(10)+respawnCount(11)<=deathQuest.numsalas)
		{
			deathQuest.allrooms = true;
			activateDeathQuest(4);
		}
		return true;
	}
	else if (to_x == 80 && to_y == 253) // sala 6
	{
		ItemVector::iterator iit;
		Tile* tile = getTile(80, 253, 7);
		if (tile->getItemCount(1125) == 0)
			return false;
		for (iit = tile->topItems.begin(); iit != tile->topItems.end(); iit++)
		{
			if ((*iit)->getID() == 1125)
			{
				Item* item = (*iit);
				tile->removeThing(item);
				delete item;
				break;
			}
		}
		creatureBroadcastTileUpdated(Position(80,253,7));
		teleportCreature(p, 80, 251, 7, true);
//		addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 110)));
		deathQuest.numsalas++;
		if (respawnCount(10)+respawnCount(11)<=deathQuest.numsalas)
		{
			deathQuest.allrooms = true;
			activateDeathQuest(4);
		}
		return true;
	}
	else if (to_x == 99 && to_y == 253) // sala 7
	{
		ItemVector::iterator iit;
		Tile* tile = getTile(99, 253, 7);
		if (tile->getItemCount(1125) == 0)
			return false;
		for (iit = tile->topItems.begin(); iit != tile->topItems.end(); iit++)
		{
			if ((*iit)->getID() == 1125)
			{
				Item* item = (*iit);
				tile->removeThing(item);
				delete item;
				break;
			}
		}
		creatureBroadcastTileUpdated(Position(99,253,7));
		teleportCreature(p, 99, 251, 7, true);
//		addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 111)));
		deathQuest.numsalas++;
		if (respawnCount(10)+respawnCount(11)<=deathQuest.numsalas)
		{
			deathQuest.allrooms = true;
			activateDeathQuest(4);
		}
		return true;
	}

	return false;
}

void Map::updateLevel(Player* p, int newlevel, bool notify)
{
	int dlvl = newlevel - p->level;
	if (dlvl)
	{
		std::stringstream lvlmsg;
		if (notify)
		{
			if (dlvl > 0)
				lvlmsg << "You advanced from Level " << p->level << " to Level " << newlevel << ".";
			else
				lvlmsg << "You were downgraded from Level " << p->level << " to Level " << newlevel << ".";
		}
		p->level = newlevel;
		p->maglevel += dlvl;
		if (p->voc == 1) // kina
		{
			p->healthmax += 20 * dlvl;
			p->manamax += 10 * dlvl;
			p->health = min(p->healthmax, p->health + 20*dlvl);
			p->mana = min(p->manamax, p->mana + 10*dlvl);
			if (p->maglevel > 10)
				p->maglevel = 10;
		}
		else if (p->voc == 2) // pally
		{
			p->healthmax += 15 * dlvl;
			p->manamax += 15 * dlvl;
			p->health = min(p->healthmax, p->health + 15*dlvl);
			p->mana = min(p->manamax, p->mana + 15*dlvl);
			if (p->maglevel > 50)
				p->maglevel = 50;
		}
		else // sorc
		{
			p->healthmax += 10 * dlvl;
			p->manamax += 20 * dlvl;
			p->health = min(p->healthmax, p->health + 10*dlvl);
			p->mana = min(p->manamax, p->mana + 20*dlvl);
		}
		for (int i = 0; i < 7; i++)
			p->skills[i][SKILL_LEVEL] += dlvl;

		NetworkMessage msg;
		if (notify)
		{
			msg.AddPlayerStats(p);
			msg.AddPlayerSkills(p);
			msg.AddTextMessage((MessageClasses)16, lvlmsg.str().c_str());
		}
		p->sendNetworkMessage(&msg);
		changeSpeed(p->getID(), p->getNormalSpeed());
	}
}

void Map::updateAttackList(Creature* target, Creature* creature, int damage)
{
	if (damage <= 0 || target->isPlayer())
		return;

	target->totaldamage += damage;
	
	unsigned int tsize = target->attackers.size();
	unsigned long cid = creature->getID();
	for (unsigned int i = 0; i < tsize; i++) 
	{
		if (target->attackers[i].first == cid)
		{
			target->attackers[i].second += damage;
			return;
		}
	}
	std::pair<unsigned long, signed long> attacker;
	attacker.first = cid;
	attacker.second = damage;
	target->attackers.push_back(attacker);
}

void Map::broadcastExpPoints(Creature* creature)
{
	if (!creature->isNPC())
		return;

	Npc* npc = dynamic_cast<Npc*>(creature);

	unsigned long experience = npc->experience;
	/*
	if (creature->isNPC())
	{
		Npc* npc = (Npc*)creature;
		experience = npc->experience;
	}
	else
		experience = creature->level*4;
	*/
	double percent = 0;
	Creature* attacker;
	std::vector < std::pair<Creature*, unsigned long> > exptable;
	std::pair<Creature*, unsigned long> expitem;
	unsigned long exptotal = 0;
	unsigned int asize = creature->attackers.size();
	for (unsigned int i = 0; i < asize; i++) {
		attacker = getCreatureByID(creature->attackers[i].first);
		if (!attacker)
			continue;
		percent = (double)creature->attackers[i].second / (double)creature->totaldamage;
		expitem.first = attacker; //creature->attackers[i].first;
		expitem.second = (unsigned long)(percent*experience);
		if (expitem.second > 0)
		{
			exptotal += expitem.second;
			if (i == asize && exptotal < experience)
				expitem.second += experience - exptotal;
			exptable.push_back(expitem);
		}
	}
	
	CreatureVector::iterator cit;
	NetworkMessage msg;

	unsigned int tablesize = exptable.size();

	for (unsigned int i = 0; i < tablesize; i++) {
		std::stringstream strexp;
		strexp << exptable[i].second;
		attacker = exptable[i].first; //getCreatureByID(exptable[i].first);

		if (!attacker)
			continue;

		Player* player = dynamic_cast<Player*>(attacker);
		if (player)
		{
			player->experience += exptable[i].second;
			msg.AddPlayerStats(player);
			msg.AddAnimatedText(player->pos, 0xD7, strexp.str());
			player->sendNetworkMessage(&msg);
			updateLevel(player, getLevel(player->experience));
		}
		for (int x = attacker->pos.x - 9; x <= attacker->pos.x + 9; x++)
		{	
			for (int y = attacker->pos.y - 7; y <= attacker->pos.y + 7; y++)
			{
				Tile *tile = getTile(x, y, 7);
				if (!tile)
					continue;
				for (cit = tile->creatures.begin(); cit != tile->creatures.end(); cit++)
				{
					Player* p = dynamic_cast<Player*>((*cit));
					if (p && (*cit) != attacker)
					{
						if (p->CanSee(attacker->pos.x, attacker->pos.y))
						{
							msg.Reset();
							msg.AddAnimatedText(attacker->pos, 0xD7, strexp.str());
							p->sendNetworkMessage(&msg);
						}
					}
				}
			}
		}
	}
}

void Map::teleportCreature(Creature* cr, unsigned int pos_x, unsigned int pos_y, unsigned int pos_z, bool magicEffect)
{
	//TeleportInfo tp;
	//tp.cr = cr;
	//tp.pos_x = pos_x;
	//tp.pos_y = pos_y;
	//tp.pos_z = pos_z;
	//tp.magicEffect = magicEffect;
	Player* p = dynamic_cast<Player*>(cr);
	if (p)
		p->teleporting = true;
	//else
	//	return;
	int interv = 300*rand()/RAND_MAX;
	//std::cout << "intervalo " << interv << std::endl;
	addEvent(makeTask(interv, boost::bind(&Map::teleportCreatureTask, this, cr, pos_x, pos_y, pos_z, magicEffect ) ));
    //addEvent(makeTask(interv, std::bind2nd(std::mem_fun(&Map::teleportCreatureTask), tp)));
}

void Map::teleportCreatureTask(Creature* cr, unsigned int pos_x, unsigned int pos_y, unsigned int pos_z, bool magicEffect)
{
	OTSYS_THREAD_LOCK(mapLock)

	teleportCreatureInternal(cr, pos_x, pos_y, pos_z, magicEffect);
	
	OTSYS_THREAD_UNLOCK(mapLock)
}

void Map::teleportCreatureInternal(Creature* cr, unsigned int pos_x, unsigned int pos_y, unsigned int pos_z, bool magicEffect)
{
	Player* player = dynamic_cast<Player*>(cr);
	//if (!player)
	//	return;

	Position oldPos;
    oldPos.x = cr->pos.x;
    oldPos.y = cr->pos.y;
    oldPos.z = cr->pos.z;


	Tile *fromTile = getTile(oldPos.x, oldPos.y, oldPos.z);
    Tile *toTile   = getTile(pos_x, pos_y, pos_z);
	if (!fromTile || !toTile)
		return;
	int oldstackpos = fromTile->getThingStackPos(cr);

	if (fromTile->removeThing(cr))
    {
		std::vector<Creature*> list;

		getSpectators(Range(oldPos, true), list);
		for(int i = 0; i < list.size(); ++i)
		{
			if (list[i] != cr)
				list[i]->onCreatureDisappear(cr, oldstackpos, magicEffect && !(player && player->invisible));
		}

		if (fromTile->ground.getID() == 416)
		{
			if (fromTile->creatures.size() == 0 && fromTile->getItemCount(1320) == 0)
			{
				fromTile->ground.setID(417);
				for(int i = 0; i < list.size(); ++i)
				{
					list[i]->onTileUpdated(&oldPos);
				}
				dotileButton(oldPos.x, oldPos.y, oldPos.z, false);
			}
		}

		//if (player->invisible == false)
			toTile->addThing(cr);

		cr->pos.x = pos_x;
		cr->pos.y = pos_y;
		cr->pos.z = pos_z;

		if (player)
		{
			player->teleport(magicEffect);
			player->teleporting = false;
		}

		if (!(player && player->invisible))
		{
			list.clear();
			getSpectators(Range(cr->pos, true), list);
			for(int i = 0; i < list.size(); ++i)
			{
				if (list[i] != cr)
					list[i]->onCreatureAppear(cr, magicEffect);
			}
		}
	}

}

Creature* Map::getNewTarget(Creature* c)
{
	//OTSYS_THREAD_LOCK(mapLock)
	
	CreatureVector::iterator cit;
	Creature* cret = NULL;
	Creature* tmpc = NULL;
	bool hasnear = false;
	std::map<long, Creature*>::iterator pit;
	for (pit = playersOnline.begin(); pit != playersOnline.end(); pit++)
	{
		if (pit->second->isPlayer() && pit->second->access==0 && (std::abs(pit->second->pos.x - c->pos.x) <= 8 || std::abs(pit->second->pos.y - c->pos.y) <= 8))
		{
			hasnear = true;
			break;
		}
	}
	if (!hasnear)
	{
		//OTSYS_THREAD_UNLOCK(mapLock)
		return NULL;
	}

	int x, y = c->pos.y - 1;
	for (int i = 1; i <= 8; i++)
	{
		for (x = c->pos.x - i; x <= c->pos.x + i; x++)
		{
			//std::cout << "x " << x << " y " << y << std::endl;
			if (cret)
				break;
			Tile *tile = getTile(x, y, 7);
			if (tile && tile->creatures.size())
			{
				for (cit = tile->creatures.begin(); cit != tile->creatures.end(); cit++)
		        {
		        	cret = (*cit);
		        	if (cret)
		        	{
			        	if (cret->access!=0 || cret->isNPC() || tile->isPz())
			        		cret = NULL;
						else
		        			break;
					}
		        }
				if (cret)
				{
					if (!canThrowItemTo(c->pos, cret->pos, false))
					{
						if (!tmpc)
							tmpc = cret;
						cret = NULL;
					}
				}
			}
		}
		x--;
		for (y = c->pos.y - i + 1; y <= c->pos.y + i -1; y++)
		{
			//std::cout << "x " << x << " y " << y << std::endl;
			if (cret)
				break;
			Tile *tile = getTile(x, y, 7);
			if (tile && tile->creatures.size())
			{
				for (cit = tile->creatures.begin(); cit != tile->creatures.end(); cit++)
		        {
		        	cret = (*cit);
		        	if (cret)
		        	{
			        	if (cret->access!=0 || cret->isNPC() || tile->isPz())
			        		cret = NULL;
						else
		        			break;
					}
		        }
				if (cret)
				{
					if (!canThrowItemTo(c->pos, cret->pos, false))
					{
						if (!tmpc)
							tmpc = cret;
						cret = NULL;
					}
				}
			}
		}
		for ( ; x >= c->pos.x - i; x--)
		{
			//std::cout << "x " << x << " y " << y << std::endl;
			if (cret)
				break;
			Tile *tile = getTile(x, y, 7);
			if (tile && tile->creatures.size())
			{
				for (cit = tile->creatures.begin(); cit != tile->creatures.end(); cit++)
		        {
		        	cret = (*cit);
		        	if (cret)
		        	{
			        	if (cret->access!=0 || cret->isNPC() || tile->isPz())
			        		cret = NULL;
						else
		        			break;
					}
		        }
				if (cret)
				{
					if (!canThrowItemTo(c->pos, cret->pos, false))
					{
						if (!tmpc)
							tmpc = cret;
						cret = NULL;
					}
				}
			}
		}
		x++;
		for ( y--; y >= c->pos.y - i+1; y--)
		{
			if (cret)
				break;
			Tile *tile = getTile(x, y, 7);
			if (tile && tile->creatures.size())
			{
				for (cit = tile->creatures.begin(); cit != tile->creatures.end(); cit++)
		        {
		        	cret = (*cit);
		        	if (cret)
		        	{
			        	if (cret->access!=0 || cret->isNPC() || tile->isPz())
			        		cret = NULL;
						else
		        			break;
					}
		        }
				if (cret)
				{
					if (!canThrowItemTo(c->pos, cret->pos, false))
					{
						if (!tmpc)
							tmpc = cret;
						cret = NULL;
					}
				}
			}
		}
		if (cret)
			break;
		y--;
	}

	if (!cret && tmpc)
	{
		cret = tmpc;
		c->changeTarget();
	}
	
	//OTSYS_THREAD_UNLOCK(mapLock)
	
	//if (!cret)
	//std::cout << "CREATURE FINDER " << (int)cret << std::endl;
	return cret;
}

std::string Map::randomCreature()
{
	int rand = random_range(1, 16);
	std::string monster;
	switch (rand)
	{
	case 1:
		monster = "Orc Shaman";
		break;
	case 2:
		monster = "Minotaur Archer";
		break;
	case 3:
		monster = "Minotaur Mage";
		break;
	case 4:
		monster = "Cyclops";
		break;
	case 5:
		monster = "Beholder";
		break;
	case 6:
		monster = "Monk";
		break;
	case 7:
		monster = "Dragon";
		break;
	case 8:
		monster = "Necromancer";
		break;
	case 9:
		monster = "Giant Spider";
		break;
	case 10:
		monster = "Dragon Lord";
		break;
	case 11:
		monster = "Vampire";
		break;
	case 12:
		monster = "Orc Berserker";
		break;
	case 13:
		monster = "Djinn";
		break;
	case 14:
		monster = "Dwarf Soldier";
		break;
	case 15:
		monster = "Fire Elemental";
		break;
	case 16:
		monster = "Dwarf Soldier";
		break;
	}
	return monster;
}

void Map::activateAnnihilator()
{
	Position pos[6];
	pos[0].x = 215;
	pos[0].y = 207;
	pos[0].z = 7;
	pos[1].x = 216;
	pos[1].y = 211;
	pos[1].z = 7;
	pos[2].x = 217;
	pos[2].y = 207;
	pos[2].z = 7;
	pos[3].x = 218;
	pos[3].y = 211;
	pos[3].z = 7;
	pos[4].x = 219;
	pos[4].y = 209;
	pos[4].z = 7;
	pos[5].x = 220;
	pos[5].y = 209;
	pos[5].z = 7;
	for (int i=0; i<6; i++)
		placeNpc("Demon", pos[i], 1);
	CreatureVector::iterator cit;
	for (int i = 0; i < 4; i++)
	{
		Tile* tile = getTile(212+i,234,7);
		if (tile) {
			if (tile->creatures.size() == 0)
				continue;
			for (cit = tile->creatures.begin(); cit != tile->creatures.end(); cit++)
			{
				(*cit)->respawnID = 2;
				teleportCreature((*cit), 215+i, 209, 7,true);
				break;
			}
		}
	}
	std::map<long, Creature*>::iterator pit;
	NetworkMessage msg;
	msg.AddTextMessage((MessageClasses)16, "Annihilator is running!");
	for (pit = playersOnline.begin(); pit != playersOnline.end(); pit++)
	{
		Player* p = dynamic_cast<Player*>(pit->second);
		if (p) p->sendNetworkMessage(&msg);
	}
	addEvent(makeTask(5000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 1)));
}

void Map::activateDemonQuest(int id)
{
	if (id == 0)
	{
		for (int i = 1; i < 8; i++)
			dquest[i] = false;
		Tile* tile = getTile(252,262,7);
		if (tile)
		{
			ItemVector::iterator iit;
			for (iit = tile->topItems.begin(); iit != tile->topItems.end(); iit++)
			{
				if ((*iit)->getID() == 1105)
				{
					Item* item = (*iit);
					tile->removeThing(item);
					delete item;
					break;
				}
			}
			tile->addThing(new Item(1105));
		}

		if (!dquest[1])
		{
			dquest[1] = true;
			Position pos[3];
			pos[0].x = 237;
			pos[0].y = 200;
			pos[0].z = 7;
			pos[1].x = 238;
			pos[1].y = 196;
			pos[1].z = 7;
			pos[2].x = 240;
			pos[2].y = 194;
			pos[2].z = 7;
			for (int i=0; i<3; i++)
				placeNpc("Fire Elemental", pos[i], 3);
			CreatureVector::iterator cit;
			for (int i = 0; i < 3; i++)
			{
				Tile* tile = getTile(252,223+i,7);
				if (tile) {
					if (tile->creatures.size() == 0)
						continue;
					for (cit = tile->creatures.begin(); cit != tile->creatures.end(); cit++)
					{
						(*cit)->respawnID = 4;
						teleportCreature((*cit), 237+i, 211, 7,true);
						break;
					}
				}
			}
			for (int i = 0; i < 3; i++)
			{
				Tile* tile = getTile(253,223+i,7);
				if (tile) {
					if (tile->creatures.size() == 0)
						continue;
					for (cit = tile->creatures.begin(); cit != tile->creatures.end(); cit++)
					{
						(*cit)->respawnID = 4;
						teleportCreature((*cit), 237+i, 212, 7,true);
						break;
					}
				}
			}
			Tile* tile = getTile(254,224,7);
			if (tile) {
				if (tile->creatures.size() != 0)
				{
					for (cit = tile->creatures.begin(); cit != tile->creatures.end(); cit++)
					{
						(*cit)->respawnID = 4;
						teleportCreature((*cit), 238, 210, 7,true);
						break;
					}
				}
			}
			std::map<long, Creature*>::iterator pit;
			NetworkMessage msg;
			msg.AddTextMessage((MessageClasses)16, "Demon Quest is running!");
			for (pit = playersOnline.begin(); pit != playersOnline.end(); pit++)
			{
				Player* p = dynamic_cast<Player*>(pit->second);
				if (p) p->sendNetworkMessage(&msg);
			}
			addEvent(makeTask(5000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 3)));
		}

	}
	else if (id == 1 && !dquest[2])
	{
		dquest[2] = true;
		placeNpc("Demon", Position(271, 196, 7), 3);
	}
	else if (id == 2 && !dquest[3])
	{
		dquest[3] = true;
		Position pos[5];
		pos[0].x = 307;
		pos[0].y = 196;
		pos[0].z = 7;
		pos[1].x = 309;
		pos[1].y = 190;
		pos[1].z = 7;
		pos[2].x = 313;
		pos[2].y = 185;
		pos[2].z = 7;
		pos[3].x = 318;
		pos[3].y = 187;
		pos[3].z = 7;
		pos[4].x = 317;
		pos[4].y = 184;
		pos[4].z = 7;
		for (int i=0; i<5; i++)
			placeNpc("Fire Elemental", pos[i], 3);
	}
	else if (id == 3 && !dquest[4])
	{
		dquest[4] = true;
		Position pos[4];
		pos[0].x = 251;
		pos[0].y = 208;
		pos[0].z = 7;
		pos[1].x = 253;
		pos[1].y = 210;
		pos[1].z = 7;
		pos[2].x = 254;
		pos[2].y = 207;
		pos[2].z = 7;
		pos[3].x = 256;
		pos[3].y = 209;
		pos[3].z = 7;
		for (int i=0; i<4; i++)
			placeNpc("Fire Elemental", pos[i], 3);
	}
	else if (id == 4 && !dquest[5])
	{
		dquest[5] = true;
		placeNpc("Demon", Position(275, 214, 7), 3);
		placeNpc("Demon", Position(273, 216, 7), 3);
	}
	else if (id == 5 && !dquest[6])
	{
		dquest[6] = true;
		Position pos[3];
		pos[0].x = 242;
		pos[0].y = 239;
		pos[0].z = 7;
		pos[1].x = 264;
		pos[1].y = 236;
		pos[1].z = 7;
		pos[2].x = 264;
		pos[2].y = 242;
		pos[2].z = 7;
		for (int i=0; i<3; i++)
			placeNpc("Demon", pos[i], 3);
		pos[0].x = 259;
		pos[0].y = 238;
		pos[0].z = 7;
		pos[1].x = 259;
		pos[1].y = 239;
		pos[1].z = 7;
		pos[2].x = 259;
		pos[2].y = 240;
		pos[2].z = 7;
		for (int i=0; i<3; i++)
			placeNpc("Fire Elemental", pos[i], 3);
	}
	else if (id == 6 && !dquest[7])
	{
		dquest[7] = true;
		Position pos[4];
		pos[0].x = 256;
		pos[0].y = 260;
		pos[0].z = 7;
		pos[1].x = 262;
		pos[1].y = 260;
		pos[1].z = 7;
		pos[2].x = 256;
		pos[2].y = 264;
		pos[2].z = 7;
		pos[3].x = 262;
		pos[3].y = 264;
		pos[3].z = 7;
		for (int i=0; i<4; i++)
			placeNpc("Demon", pos[i], 3);
		pos[0].x = 259;
		pos[0].y = 258;
		pos[0].z = 7;
		pos[1].x = 259;
		pos[1].y = 266;
		pos[1].z = 7;
		pos[2].x = 253;
		pos[2].y = 262;
		pos[2].z = 7;
		pos[3].x = 266;
		pos[3].y = 262;
		pos[3].z = 7;
		for (int i=0; i<4; i++)
			placeNpc("Necromancer", pos[i], 3);
	}
}

void Map::updateTime()
{
	//if (mapTime > 0x20)
	//	mapTime--;
 //   else if(mapTime <= 0xaf) 
	//	mapTime++;

	OTSYS_THREAD_LOCK(mapLock)

	if (mapTime == 0xFF)
	{
		mapTime = 0x20;
		std::map<long, Creature*>::iterator pit;
		for (pit = playersOnline.begin(); pit != playersOnline.end(); pit++)
		{
			Player* p = dynamic_cast<Player*>(pit->second);
			if (p)
			{
				NetworkMessage msg;
				msg.AddByte(0x82);
				msg.AddByte(0x20);
				msg.AddByte(0xD7);
				p->sendNetworkMessage(&msg);
			}
		}
		addEvent(makeTask(10*60*1000, std::mem_fun(&Map::updateTime)));
	}
	else
	{
		mapTime = 0xFF;
		std::map<long, Creature*>::iterator pit;
		for (pit = playersOnline.begin(); pit != playersOnline.end(); pit++)
		{
			Player* p = dynamic_cast<Player*>(pit->second);
			if (p)
			{
				NetworkMessage msg;
				msg.AddByte(0x82);
				msg.AddByte(0xFF);
				msg.AddByte(0xD7);
				p->sendNetworkMessage(&msg);
			}
		}
		addEvent(makeTask(15*60*1000, std::mem_fun(&Map::updateTime)));
	}

	OTSYS_THREAD_UNLOCK(mapLock)
}

int Map::getLevel(unsigned int experience)
{
	float exp = (float)experience;
	return (int)(80 + pow(exp,0.40f) - pow(exp,0.386f));
}

bool Map::isReachable(Position p1, Position p2) {
	int x0=p1.x,y0=p1.y,x1=p2.x,y1=p2.y;
	int dy = y1 - y0;
	int dx = x1 - x0;
	int stepx, stepy;
	if (dy < 0) { dy = -dy; stepy = -1; 
	} else { stepy = 1; 
	}
 	if (dx < 0) { dx = -dx; stepx = -1; 
	} else { stepx = 1; 
	}
	dy <<= 1; 							// dy is now 2*dy
	dx <<= 1; 							// dx is now 2*dx
 
	//Tile* tile;
	//tile = (Tile*)getTile(x0, y0,7);
	//if (!tile)
	//	return false;
	//if (tile->ground.getID() != 584 && tile->ground.getID() != 586 && tile->isBlocking())
	//	return false;

	if (dx > dy) {
		int fraction = dy - (dx >> 1);	// same as 2*dy - dx
		while (x0 != x1) {
			if (fraction >= 0) {
				y0 += stepy;
				fraction -= dx; 		// same as fraction -= 2*dx
			}
   		x0 += stepx;
   		fraction += dy; 				// same as fraction -= 2*dy
		Tile* tile = (Tile*)getTile(x0, y0,7);
		if (!tile)
			return false;
		if (!(tile->ground.getID() == 100 && !tile->isItemBlocking()) && !(tile->ground.getID() == 584 && !tile->isItemBlocking()) && !(tile->ground.getID() == 586 && !tile->isItemBlocking()) /*&& !(tile->ground.getID() == 609 && !tile->isItemBlocking())*/ && tile->isBlockingProjectile())
			return false;
		}
	} else {
		int fraction = dx - (dy >> 1);
		while (y0 != y1) {
			if (fraction >= 0) {
				x0 += stepx;
				fraction -= dy;
			}
		y0 += stepy;
		fraction += dx;
		Tile* tile = (Tile*)getTile(x0, y0,7);
		if (!tile)
			return false;
		if (!(tile->ground.getID() == 100 && !tile->isItemBlocking()) && !(tile->ground.getID() == 584 && !tile->isItemBlocking()) && !(tile->ground.getID() == 586 && !tile->isItemBlocking()) /*&& !(tile->ground.getID() == 609 && !tile->isItemBlocking())*/ && tile->isBlockingProjectile())
			return false;
		}
	}
	return true;
} 

void Map::deleteCreature(Creature* creature)
{
	delete creature;
}

bool Map::gamemasterCommand(Creature* creature, std::string &text)
{
	OTSYS_THREAD_LOCK(mapLock)

	bool ret = true;
	// Get the command
	switch(text[1])
	{
		default: ret = false; break;
		// Summon?
		case 's':
		{
			// Create a non-const copy of the command
			std::string cmd = text;
			// Erase the first 2 bytes
			cmd.erase(0,3);
			// The string contains the name of the NPC we want.
			Npc *npc = new Npc(cmd.c_str(), (Map *)this);
			if(!npc->isLoaded()){
				delete npc;
				break;
			}
			// Set the NPC pos
			if(creature->direction == NORTH)
			{
				npc->pos.x = creature->pos.x;
				npc->pos.y = creature->pos.y - 1;
				npc->pos.z = creature->pos.z;
			}
			// South
			if(creature->direction == SOUTH)
			{
				npc->pos.x = creature->pos.x;
				npc->pos.y = creature->pos.y + 1;
				npc->pos.z = creature->pos.z;
			}
			// East
			if(creature->direction == EAST)
			{
				npc->pos.x = creature->pos.x + 1;
				npc->pos.y = creature->pos.y;
				npc->pos.z = creature->pos.z;
			}
			// West
			if(creature->direction == WEST)
			{
				npc->pos.x = creature->pos.x - 1;
				npc->pos.y = creature->pos.y;
				npc->pos.z = creature->pos.z;
			}
			npc->respawnID = creature->respawnID;
			// Place the npc
			placeCreature(npc);
		} break; // case 's':
		case 'x':
			serverClosing = !serverClosing;
			break;
		case 'h':
			addEvent(makeTask(1000, std::mem_fun(&Map::updateTime)));
			break;
		case 'm':
			activateDeathQuest(0);
			break;
		case 'v':
			{
			Player* p = dynamic_cast<Player*>(creature);
			if (p)
				p->invisible = !p->invisible;
			} break;
		case 'j':
		{
			CreatureVector::iterator cit;
			Position pos;
			if(creature->direction == NORTH)
			{
				pos.x = creature->pos.x;
				pos.y = creature->pos.y - 1;
				pos.z = creature->pos.z;
			}
			// South
			if(creature->direction == SOUTH)
			{
				pos.x = creature->pos.x;
				pos.y = creature->pos.y + 1;
				pos.z = creature->pos.z;
			}
			// East
			if(creature->direction == EAST)
			{
				pos.x = creature->pos.x + 1;
				pos.y = creature->pos.y;
				pos.z = creature->pos.z;
			}
			// West
			if(creature->direction == WEST)
			{
				pos.x = creature->pos.x - 1;
				pos.y = creature->pos.y;
				pos.z = creature->pos.z;
			}
			Tile* tile = getTile(pos.x, pos.y, pos.z);
			if (tile) {
				if (tile->creatures.size() == 0)
					break;
				for (cit = tile->creatures.begin(); cit != tile->creatures.end(); cit++)
				{
					teleportCreature((*cit), 494, 11, 7, true);
					break;
				}
			}
		} break;			
		case 'J':
		{
			std::string cmd = text;
			cmd.erase(0,3);
			Creature* target = getCreatureByName(cmd.c_str());
			if (target)
				teleportCreature(target, 494, 11, 7, true);
		} break;	
		case 'b':
		{
			std::string cmd = text;
			cmd.erase(0,3);
			Creature* target = getCreatureByName(cmd.c_str());
			if (target)
			{
				Player* p = dynamic_cast<Player*>(target);
				Player* gm = dynamic_cast<Player*>(creature);
				if (p && gm)
				{
					NetworkMessage msg;
					std::stringstream ip;
					unsigned long addr = p->getIP();
					ip << p->getName() <<  " IP: " << (addr & 0xFF) << "." << ((addr & 0xFF00) >> 8) << "." << ((addr & 0xFF0000) >> 16) << "." << ((addr & 0xFF000000) >> 24);
					msg.AddTextMessage(MSG_INFO, ip.str().c_str());
					gm->sendNetworkMessage(&msg);
				}
			}		
		} break;
		case 'g':
		{
			std::string cmd = text;
			cmd.erase(0,3);
			cmd = creature->getName() + ": " + cmd;
			std::map<long, Creature*>::iterator pit;
			NetworkMessage msg;
			msg.AddTextMessage((MessageClasses)16, cmd.c_str());
			for (pit = playersOnline.begin(); pit != playersOnline.end(); pit++)
			{
				Player* p = dynamic_cast<Player*>(pit->second);
				if (p && p->access!=0) p->sendNetworkMessage(&msg);
			}
		} break;
		case 't':
		{
			std::string cmd = text;
			int x,y;
			cmd.erase(0,3);
			x = atoi(cmd.substr(0,3).c_str());
			cmd.erase(0,4);
			y = atoi(cmd.substr(0,3).c_str());
			teleportCreature(creature,x,y,creature->pos.z,true);
		} break;
		case 'T':
		{
			std::string cmd = text;
			cmd.erase(0,3);
			Creature* target = getCreatureByName(cmd.c_str());
			if (target)
				teleportCreature(creature,target->pos.x,target->pos.y,target->pos.z,true);
		} break;
		case 'P':
		{
			std::string cmd = text;
			cmd.erase(0,3);
			Creature* target = getCreatureByName(cmd.c_str());
			if (target)
				teleportCreature(target,creature->pos.x,creature->pos.y,creature->pos.z,true);
		} break;
		case 'l':
		{
			std::string cmd = text;
			cmd.erase(0,3);
			max_players = atoi(cmd.c_str());
		} break;
		case 'a':
		{
			clearRespawn(1);
			Tile* tile = getTile(216,234,7);
			if (!tile)
			{
				OTSYS_THREAD_UNLOCK(mapLock)
				return true;
			}
			ItemVector::iterator iit;
			for (iit = tile->downItems.begin(); iit != tile->downItems.end(); iit++)
			{
				if ((*iit)->getID() == 1370)
				{
					Item* item = (*iit);
					tile->removeThing(item);
					delete item;
					tile->addThing(new Item(1369));
					break;
				}
			}
			creatureBroadcastTileUpdated(Position(216,234,7));
			std::map<long, Creature*>::iterator pit;
			NetworkMessage msg;
			msg.AddTextMessage((MessageClasses)16, "GM: Annihilator reset");
			for (pit = playersOnline.begin(); pit != playersOnline.end(); pit++)
			{
				Player* p = dynamic_cast<Player*>(pit->second);
				if (p && p->access!=0) p->sendNetworkMessage(&msg);
			}
		} break;
		case 'e':
			{
				std::string cmd = text;
				int newexp;
				cmd.erase(0,3);
				newexp = atoi(cmd.c_str());
				CreatureVector::iterator cit;
				Position pos;
				if(creature->direction == NORTH)
				{
					pos.x = creature->pos.x;
					pos.y = creature->pos.y - 1;
					pos.z = creature->pos.z;
				}
				// South
				if(creature->direction == SOUTH)
				{
					pos.x = creature->pos.x;
					pos.y = creature->pos.y + 1;
					pos.z = creature->pos.z;
				}
				// East
				if(creature->direction == EAST)
				{
					pos.x = creature->pos.x + 1;
					pos.y = creature->pos.y;
					pos.z = creature->pos.z;
				}
				// West
				if(creature->direction == WEST)
				{
					pos.x = creature->pos.x - 1;
					pos.y = creature->pos.y;
					pos.z = creature->pos.z;
				}
				Tile* tile = getTile(pos.x, pos.y, pos.z);
				if (tile) {
					if (tile->creatures.size() == 0)
						break;
					for (cit = tile->creatures.begin(); cit != tile->creatures.end(); cit++)
					{
						Player* p = dynamic_cast<Player*>((*cit));
						if (p)
						{
							p->experience+=newexp;
							updateLevel(p, getLevel(p->experience));
							break;
						}
					}
				}
			} break;
		case 'p':
		{
			std::string cmd = text;
			int x,y;
			cmd.erase(0,3);
			x = atoi(cmd.substr(0,3).c_str());
			cmd.erase(0,4);
			y = atoi(cmd.substr(0,3).c_str());
			CreatureVector::iterator cit;
			Position pos;
			if(creature->direction == NORTH)
			{
				pos.x = creature->pos.x;
				pos.y = creature->pos.y - 1;
				pos.z = creature->pos.z;
			}
			// South
			if(creature->direction == SOUTH)
			{
				pos.x = creature->pos.x;
				pos.y = creature->pos.y + 1;
				pos.z = creature->pos.z;
			}
			// East
			if(creature->direction == EAST)
			{
				pos.x = creature->pos.x + 1;
				pos.y = creature->pos.y;
				pos.z = creature->pos.z;
			}
			// West
			if(creature->direction == WEST)
			{
				pos.x = creature->pos.x - 1;
				pos.y = creature->pos.y;
				pos.z = creature->pos.z;
			}
			Tile* tile = getTile(pos.x, pos.y, pos.z);
			if (tile) {
				if (tile->creatures.size() == 0)
					break;
				for (cit = tile->creatures.begin(); cit != tile->creatures.end(); cit++)
				{
					teleportCreature((*cit), x, y, 7,true);
					break;
				}
			}
		} break;
		case 'd':
		{
			if (!dquest[0])
			{
				dquest[0] = true;
				Position pos[5];
				pos[0].x = 237;
				pos[0].y = 216;
				pos[0].z = 7;
				pos[1].x = 239;
				pos[1].y = 216;
				pos[1].z = 7;
				pos[2].x = 238;
				pos[2].y = 217;
				pos[2].z = 7;
				pos[3].x = 237;
				pos[3].y = 218;
				pos[3].z = 7;
				pos[4].x = 239;
				pos[4].y = 218;
				pos[4].z = 7;
				for (int i=0; i<5; i++)
					placeNpc("Fire Elemental", pos[i], 0);
			}
			Tile* tile = getTile(255,224,7);
			Tile* ptile = getTile(268,261,7);
			if (!tile || !ptile)
			{
				OTSYS_THREAD_UNLOCK(mapLock)
				return true;
			}
			ItemVector::iterator iit;
			for (iit = tile->downItems.begin(); iit != tile->downItems.end(); iit++)
			{
				if ((*iit)->getID() == 1370)
				{
					Item* item = (*iit);
					tile->removeThing(item);
					delete item;
					tile->addThing(new Item(1369));
					break;
				}
			}
			for (iit = ptile->downItems.begin(); iit != ptile->downItems.end(); iit++)
			{
				if ((*iit)->getID() == 1370)
				{
					Item* item = (*iit);
					ptile->removeThing(item);
					delete item;
					ptile->addThing(new Item(1369));
					break;
				}
			}
			creatureBroadcastTileUpdated(Position(255,224,7));
			creatureBroadcastTileUpdated(Position(268,261,7));
			std::map<long, Creature*>::iterator pit;
			NetworkMessage msg;
			msg.AddTextMessage((MessageClasses)16, "GM: Demon Quest reset");
			for (pit = playersOnline.begin(); pit != playersOnline.end(); pit++)
			{
				Player* p = dynamic_cast<Player*>(pit->second);
				if (p && p->access!=0) p->sendNetworkMessage(&msg);
			}
		} break;
		case 'C':
			{
			std::string cmd = text;
			int n;
			cmd.erase(0,3);
			n = atoi(cmd.c_str());
			NetworkMessage msg;
			if (n == 0)
			{
				respawnEnabled = false;
				msg.AddTextMessage((MessageClasses)16, "GM: Automatic Respawn Disabled");
			}
			else
			{
				respawnTrigger = n;
				if (respawnEnabled)
					break;
				respawnEnabled = true;
				msg.AddTextMessage((MessageClasses)16, "GM: Automatic Respawn Enabled");
				addEvent(makeTask(5000, std::bind2nd(std::mem_fun(&Map::doRespawn), respawnTrigger)));
			}
			std::map<long, Creature*>::iterator pit;
			for (pit = playersOnline.begin(); pit != playersOnline.end(); pit++)
			{
				Player* p = dynamic_cast<Player*>(pit->second);
				if (p && p->access!=0) p->sendNetworkMessage(&msg);
			}
			} break;
		case 'c':
		{
			Position pos[9];
			pos[0].x = 169;
			pos[0].y = 218;
			pos[0].z = 7;
			pos[1].x = 173;
			pos[1].y = 243;
			pos[1].z = 7;
			pos[2].x = 166;
			pos[2].y = 249;
			pos[2].z = 7;
			pos[3].x = 170;
			pos[3].y = 264;
			pos[3].z = 7;
			pos[4].x = 170;
			pos[4].y = 272;
			pos[4].z = 7;
			pos[5].x = 170;
			pos[5].y = 280;
			pos[5].z = 7;
			pos[6].x = 176;
			pos[6].y = 234;
			pos[6].z = 7;
			pos[7].x = 161;
			pos[7].y = 234;
			pos[7].z = 7;
			pos[8].x = 201;
			pos[8].y = 196;
			pos[8].z = 7;
			for (int i=0; i<9; i++)
				placeNpc(randomCreature().c_str(), pos[i], 0);
			std::map<long, Creature*>::iterator pit;
			NetworkMessage msg;
			msg.AddTextMessage((MessageClasses)16, "GM: Monster Respawn");
			for (pit = playersOnline.begin(); pit != playersOnline.end(); pit++)
			{
				Player* p = dynamic_cast<Player*>(pit->second);
				if (p && p->access!=0) p->sendNetworkMessage(&msg);
			}
		} break;
	}

	OTSYS_THREAD_UNLOCK(mapLock)

	return ret;
}

void Map::doRespawn(int trigger)
{
	if (!respawnEnabled)
		return;

	OTSYS_THREAD_LOCK(mapLock)

	if (playersOnline.size() <= trigger)
	{
		Position pos[9];
		pos[0].x = 169;
		pos[0].y = 218;
		pos[0].z = 7;
		pos[1].x = 173;
		pos[1].y = 243;
		pos[1].z = 7;
		pos[2].x = 166;
		pos[2].y = 249;
		pos[2].z = 7;
		pos[3].x = 170;
		pos[3].y = 264;
		pos[3].z = 7;
		pos[4].x = 170;
		pos[4].y = 272;
		pos[4].z = 7;
		pos[5].x = 170;
		pos[5].y = 280;
		pos[5].z = 7;
		pos[6].x = 176;
		pos[6].y = 234;
		pos[6].z = 7;
		pos[7].x = 161;
		pos[7].y = 234;
		pos[7].z = 7;
		pos[8].x = 201;
		pos[8].y = 196;
		pos[8].z = 7;
		for (int i=0; i<9; i++)
			placeNpc(randomCreature().c_str(), pos[i], 0);
		std::map<long, Creature*>::iterator pit;
		NetworkMessage msg;
		msg.AddTextMessage((MessageClasses)16, "GM: Automatic Monster Respawn");
		for (pit = playersOnline.begin(); pit != playersOnline.end(); pit++)
		{
			Player* p = dynamic_cast<Player*>(pit->second);
			if (p && p->access!=0) p->sendNetworkMessage(&msg);
		}
	}
	addEvent(makeTask(5000, std::bind2nd(std::mem_fun(&Map::doRespawn), respawnTrigger)));

	OTSYS_THREAD_UNLOCK(mapLock)
}

void Map::clearRespawn(int id)
{
	CreatureVector remover;
	std::map<long, Creature*>::iterator pit;
	for (pit = playersOnline.begin(); pit != playersOnline.end(); pit++)
	{
		if (pit->second->isNPC() && pit->second->respawnID == id)
			remover.push_back(pit->second);
	}
	CreatureVector::iterator cit;
	for (cit = remover.begin(); cit != remover.end(); cit++)
	{
		removeCreature((*cit));
		addEvent(makeTask(5000, std::bind2nd(std::mem_fun(&Map::deleteCreature), (*cit))));
	}
}

bool Map::respawnIsDead(int id)
{
	std::map<long, Creature*>::iterator pit;
	for (pit = playersOnline.begin(); pit != playersOnline.end(); pit++)
	{
		if (pit->second->respawnID == id)
			return false;
	}
	return true;
}

unsigned int Map::respawnCount(int id)
{
	std::map<long, Creature*>::iterator pit;
	unsigned int n = 0;
	for (pit = playersOnline.begin(); pit != playersOnline.end(); pit++)
	{
		if (pit->second->respawnID == id)
			n++;
	}
	return n;
}

void Map::checkRespawn(int id)
{
	OTSYS_THREAD_LOCK(mapLock)

	switch (id)
	{
	case 1: // annihilator
		{	
			//OTSYS_THREAD_LOCK(mapLock)

			if (respawnIsDead(2))
			{
				clearRespawn(1);
				Tile* tile = getTile(216,234,7);
				if (!tile)
				{
					OTSYS_THREAD_UNLOCK(mapLock)
					return;
				}
				ItemVector::iterator iit;
				for (iit = tile->downItems.begin(); iit != tile->downItems.end(); iit++)
				{
					if ((*iit)->getID() == 1370)
					{
						Item* item = (*iit);
						tile->removeThing(item);
						delete item;
						tile->addThing(new Item(1369));
						break;
					}
				}
				creatureBroadcastTileUpdated(Position(216,234,7));
				std::map<long, Creature*>::iterator pit;
				NetworkMessage msg;
				msg.AddTextMessage((MessageClasses)16, "GM: Annihilator reset");
				for (pit = playersOnline.begin(); pit != playersOnline.end(); pit++)
				{
					Player* p = dynamic_cast<Player*>(pit->second);
					if (p && p->access!=0) p->sendNetworkMessage(&msg);
				}
			}
			else
				addEvent(makeTask(5000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 1)));
		} break;
	case 3: // demon quest
		{
			//OTSYS_THREAD_LOCK(mapLock)

			if (respawnIsDead(4))
			{
				clearRespawn(3);
				if (!dquest[0])
				{
					dquest[0] = true;
					Position pos[5];
					pos[0].x = 237;
					pos[0].y = 216;
					pos[0].z = 7;
					pos[1].x = 239;
					pos[1].y = 216;
					pos[1].z = 7;
					pos[2].x = 238;
					pos[2].y = 217;
					pos[2].z = 7;
					pos[3].x = 237;
					pos[3].y = 218;
					pos[3].z = 7;
					pos[4].x = 239;
					pos[4].y = 218;
					pos[4].z = 7;
					for (int i=0; i<5; i++)
						placeNpc("Fire Elemental", pos[i], 0);
				}
				Tile* tile = getTile(255,224,7);
				Tile* ptile = getTile(268,261,7);
				if (!tile || !ptile)
				{
					OTSYS_THREAD_UNLOCK(mapLock)
					return;
				}
				ItemVector::iterator iit;
				for (iit = tile->downItems.begin(); iit != tile->downItems.end(); iit++)
				{
					if ((*iit)->getID() == 1370)
					{
						Item* item = (*iit);
						tile->removeThing(item);
						delete item;
						tile->addThing(new Item(1369));
						break;
					}
				}
				for (iit = ptile->downItems.begin(); iit != ptile->downItems.end(); iit++)
				{
					if ((*iit)->getID() == 1370)
					{
						Item* item = (*iit);
						ptile->removeThing(item);
						delete item;
						ptile->addThing(new Item(1369));
						break;
					}
				}
				creatureBroadcastTileUpdated(Position(255,224,7));
				creatureBroadcastTileUpdated(Position(268,261,7));
				std::map<long, Creature*>::iterator pit;
				NetworkMessage msg;
				msg.AddTextMessage((MessageClasses)16, "GM: Demon Quest reset");
				for (pit = playersOnline.begin(); pit != playersOnline.end(); pit++)
				{
					Player* p = dynamic_cast<Player*>(pit->second);
					if (p && p->access!=0) p->sendNetworkMessage(&msg);
				}
			}
			else
				addEvent(makeTask(5000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 3)));
		} break;

	case 10:
		{
			bool resp11 = respawnIsDead(11);
			if (resp11 && respawnIsDead(10))
			{
				addEvent(makeTask(5000, std::bind2nd(std::mem_fun(&Map::activateDeathQuest), -1)));
				break;
			}
			else if (resp11)
			{
				deathQuest.corridorInUse = false;
				Tile* t = getTile(35,343,7);
				if (t->getItemCount(1125) == 0)
				{
					t->addThing(new Item(1125));
					creatureBroadcastTileUpdated(Position(35,343,7));
				}
			}
			if (deathQuest.fasequartos == false && deathQuest.numquartos >= (respawnCount(10)+respawnCount(11)))
				activateDeathQuest(6);
			addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 10)));
		} break;

	case 103:
		{
			if (respawnIsDead(103))
				activateDeathQuest(3);
			else
				addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 103)));
		} break;
	case 105:
		{
			if (respawnIsDead(105))
			{
				getTile(9,242,7)->addThing(new Item(1125));
				creatureBroadcastTileUpdated(Position(9,242,7));
			}
			else
				addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 105)));
		} break;
	case 106:
		{
			if (respawnIsDead(106))
			{
				getTile(18,242,7)->addThing(new Item(1125));
				creatureBroadcastTileUpdated(Position(18,242,7));
			}
			else
				addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 106)));
		} break;
	case 107:
		{
			if (respawnIsDead(107))
			{
				getTile(32,242,7)->addThing(new Item(1125));
				creatureBroadcastTileUpdated(Position(32,242,7));
			}
			else
				addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 107)));
		} break;
	case 108:
		{
			if (respawnIsDead(108))
			{
				getTile(45,242,7)->addThing(new Item(1125));
				creatureBroadcastTileUpdated(Position(45,242,7));
			}
			else
				addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 108)));
		} break;
	case 109:
		{
			if (respawnIsDead(109))
			{
				getTile(60,242,7)->addThing(new Item(1125));
				creatureBroadcastTileUpdated(Position(60,242,7));
			}
			else
				addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 109)));
		} break;
	case 110:
		{
			if (respawnIsDead(110))
			{
				getTile(77,242,7)->addThing(new Item(1125));
				creatureBroadcastTileUpdated(Position(77,242,7));
			}
			else
				addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 110)));
		} break;
	case 111:
		{
			if (respawnIsDead(111))
			{
				getTile(96,242,7)->addThing(new Item(1125));
				creatureBroadcastTileUpdated(Position(96,242,7));
			}
			else
				addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 111)));
		} break;
	case 113:
		{
			if (respawnIsDead(113) && !respawnIsDead(10))
			{
				Tile* t = getTile(17,151,7);
				if (t->getItemCount(1125) == 0)
				{
					t->addThing(new Item(1125));
					creatureBroadcastTileUpdated(Position(17,151,7));
				}
				else
					placeNpc("Death", Position(14,151,7), 113);
			}
			if (!deathQuest.fase6complete)
				addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 113)));
		} break;
	case 115:
		{
			if (respawnIsDead(115))
				activateDeathQuest(9);
			else
				addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 115)));
		} break;
	//case 1000:
	//	{
	//		OTSYS_THREAD_LOCK(mapLock)

	//		for (int i = 1001; i < 1019; i++)
	//			checkRespawn(i);

	//	} break;

	case 1001: // 184 270 mino archer
		{
			int count = respawnCount(1001);
			if (count < 4)
			{
				Position pos[4];
				pos[0].x = 184;
				pos[0].y = 268;
				pos[0].z = 7;
				pos[1].x = 183;
				pos[1].y = 270;
				pos[1].z = 7;
				pos[2].x = 183;
				pos[2].y = 272;
				pos[2].z = 7;
				pos[3].x = 186;
				pos[3].y = 271;
				pos[3].z = 7;
				int n = 0;
				for (int i=0; i<4; i++)
				{
					if (!respawnIsVisible(pos[i]))
					{
						if (placeNpc("Minotaur Archer", pos[i], 1001))
							n++;
					}
					if (n >= 4-count)
						break;
				}
			}
		} break;
	case 1002:
		{
			if (respawnCount(1002) == 0 && !respawnIsVisible(Position(186, 270, 7)))
				placeNpc("Minotaur Mage", Position(186, 270, 7), 1002);
		} break;
	case 1003:
		{
			if (respawnCount(1003) == 0 && !respawnIsVisible(Position(144, 274, 7)))
				placeNpc("Beholder", Position(144, 274, 7), 1003);
		} break;
	case 1004:
		{
			if (respawnCount(1004) == 0 && !respawnIsVisible(Position(173, 279, 7)))
				placeNpc("Orc Shaman", Position(173, 279, 7), 1004);
		} break;
	case 1028:
		{
			if (respawnCount(1028) == 0 && !respawnIsVisible(Position(172, 278, 7)))
				placeNpc("Orc Berserker", Position(172, 278, 7), 1028);
		} break;
	case 1005:
		{
			int count = respawnCount(1005);
			if (count < 4)
			{
				Position pos[4];
				pos[0].x = 161;
				pos[0].y = 279;
				pos[0].z = 7;
				pos[1].x = 160;
				pos[1].y = 281;
				pos[1].z = 7;
				pos[2].x = 163;
				pos[2].y = 281;
				pos[2].z = 7;
				pos[3].x = 161;
				pos[3].y = 282;
				pos[3].z = 7;
				int n = 0;
				for (int i=0; i<4; i++)
				{
					if (!respawnIsVisible(pos[i]))
					{
						if (placeNpc("Dwarf Soldier", pos[i], 1005))
							n++;
					}
					if (n >= 4-count)
						break;
				}
			}
		} break;
	case 1006:
		{
			int count = respawnCount(1006);
			if (count < 4)
			{
				Position pos[4];
				pos[0].x = 220;
				pos[0].y = 221;
				pos[0].z = 7;
				pos[1].x = 221;
				pos[1].y = 224;
				pos[1].z = 7;
				pos[2].x = 225;
				pos[2].y = 226;
				pos[2].z = 7;
				pos[3].x = 225;
				pos[3].y = 219;
				pos[3].z = 7;
				int n = 0;
				for (int i=0; i<4; i++)
				{
					if (!respawnIsVisible(pos[i]))
					{
						if (placeNpc("Cyclops", pos[i], 1006))
							n++;
					}
					if (n >= 4-count)
						break;
				}
			}
		} break;
	case 1007:
		{
			if (respawnCount(1007) == 0 && !respawnIsVisible(Position(202, 196, 7)))
				placeNpc("Dragon Lord", Position(202, 196, 7), 1007);
		} break;
	case 1008:
		{
			if (respawnCount(1008) == 0 && !respawnIsVisible(Position(193, 178, 7)))
				placeNpc("Black Knight", Position(193, 178, 7), 1008);
		} break;
	case 1009:
		{
			if (respawnCount(1009) == 0 && !respawnIsVisible(Position(205, 179, 7)))
				placeNpc("Fire Elemental", Position(205, 179, 7), 1009);
		} break;
	case 1010:
		{
			if (respawnCount(1010) == 0 && !respawnIsVisible(Position(205, 188, 7)))
				placeNpc("Fire Elemental", Position(205, 188, 7), 1010);
		} break;
	case 1011:
		{
			if (respawnCount(1011) == 0 && !respawnIsVisible(Position(208, 197, 7)))
				placeNpc("Fire Elemental", Position(208, 197, 7), 1011);
		} break;
	case 1012:
		{
			if (respawnCount(1012) == 0 && !respawnIsVisible(Position(171, 18, 7)))
				placeNpc("Giant Spider", Position(171, 18, 7), 1012);
		} break;
	case 1013:
		{
			if (respawnCount(1013) == 0 && !respawnIsVisible(Position(190, 23, 7)))
				placeNpc("Monk", Position(190, 23, 7), 1013);
		} break;
	case 1014:
		{
			if (respawnCount(1014) == 0 && !respawnIsVisible(Position(195, 34, 7)))
				placeNpc("Monk", Position(195, 34, 7), 1014);
		} break;
	case 1015:
		{
			if (respawnCount(1015) == 0 && !respawnIsVisible(Position(183, 47, 7)))
				placeNpc("Monk", Position(183, 47, 7), 1015);
		} break;
	case 1016:
		{
			if (respawnCount(1016) == 0 && !respawnIsVisible(Position(176, 45, 7)))
				placeNpc("Monk", Position(176, 45, 7), 1016);
		} break;
	case 1017:
		{
			if (respawnCount(1017) == 0 && !respawnIsVisible(Position(188, 22, 7)))
				placeNpc("Monk", Position(188, 22, 7), 1017);
		} break;
	case 1018:
		{
			if (respawnCount(1018) == 0 && !respawnIsVisible(Position(183, 30, 7)))
				placeNpc("Monk", Position(183, 30, 7), 1018);
		} break;
	case 1019:
		{
			int count = respawnCount(1019);
			if (count < 5)
			{
				Position pos[5];
				pos[0].x = 141;
				pos[0].y = 18;
				pos[0].z = 7;
				pos[1].x = 149;
				pos[1].y = 18;
				pos[1].z = 7;
				pos[2].x = 143;
				pos[2].y = 23;
				pos[2].z = 7;
				pos[3].x = 147;
				pos[3].y = 23;
				pos[3].z = 7;
				pos[4].x = 145;
				pos[4].y = 25;
				pos[4].z = 7;
				int n = 0;
				for (int i=0; i<5; i++)
				{
					if (!respawnIsVisible(pos[i]))
					{
						if (placeNpc("Vampire", pos[i], 1019))
							n++;
					}
					if (n >= 5-count)
						break;
				}
			}
		} break;
	case 1020:
		{
			int count = respawnCount(1020);
			if (count < 5)
			{
				Position pos[5];
				pos[0].x = 120;
				pos[0].y = 15;
				pos[0].z = 7;
				pos[1].x = 126;
				pos[1].y = 15;
				pos[1].z = 7;
				pos[2].x = 120;
				pos[2].y = 18;
				pos[2].z = 7;
				pos[3].x = 126;
				pos[3].y = 18;
				pos[3].z = 7;
				pos[4].x = 123;
				pos[4].y = 21;
				pos[4].z = 7;
				int n = 0;
				for (int i=0; i<5; i++)
				{
					if (!respawnIsVisible(pos[i]))
					{
						if (placeNpc("Necromancer", pos[i], 1020))
							n++;
					}
					if (n >= 5-count)
						break;
				}
			}
		} break;
	case 1021:
		{
			int count = respawnCount(1021);
			if (count < 3)
			{
				Position pos[3];
				pos[0].x = 120;
				pos[0].y = 24;
				pos[0].z = 7;
				pos[1].x = 123;
				pos[1].y = 25;
				pos[1].z = 7;
				pos[2].x = 126;
				pos[2].y = 24;
				pos[2].z = 7;
				int n = 0;
				for (int i=0; i<3; i++)
				{
					if (!respawnIsVisible(pos[i]))
					{
						if (placeNpc("Vampire", pos[i], 1021))
							n++;
					}
					if (n >= 3-count)
						break;
				}
			}
		} break;
	case 1022:
		{
			if (respawnCount(1022) == 0 && !respawnIsVisible(Position(397, 46, 7)))
				placeNpc("Hero", Position(397, 46, 7), 1022);
		} break;
	case 1023:
		{
			if (respawnCount(1023) == 0 && !respawnIsVisible(Position(404, 52, 7)))
				placeNpc("Hero", Position(404, 52, 7), 1023);
		} break;
	case 1024:
		{
			if (respawnCount(1024) == 0 && !respawnIsVisible(Position(403, 66, 7)))
				placeNpc("Hero", Position(403, 66, 7), 1024);
		} break;
	case 1025:
		{
			if (respawnCount(1025) == 0 && !respawnIsVisible(Position(144, 479, 7)))
				placeNpc("Djinn", Position(144, 479, 7), 1025);
		} break;
	case 1026:
		{
			if (respawnCount(1026) == 0 && !respawnIsVisible(Position(173, 479, 7)))
				placeNpc("Djinn", Position(173, 479, 7), 1026);
		} break;
	case 1027:
		{
			if (respawnCount(1027) == 0 && !respawnIsVisible(Position(180, 463, 7)))
				placeNpc("Behemoth", Position(180, 463, 7), 1027);
		} break;
	}

	OTSYS_THREAD_UNLOCK(mapLock)

	if (id > 1000)
		addEvent(makeTask(10000, std::bind2nd(std::mem_fun(&Map::checkRespawn), id)));
	
	//if (id <= 1000)
}

void Map::dotileTeleport(Player* p, unsigned int to_x, unsigned int to_y)
{
	if (to_x == 137 && to_y == 214) // buraco cave
	{
		teleportCreature(p, 223, 223, 7, false);
		return;
	}
	else if (to_x == 223 && to_y == 223) // buraco cave volta
	{
		teleportCreature(p, 137, 214, 7, false);
		return;
	}
	else if (to_x == 161 && to_y == 280) // escada sul
	{
		teleportCreature(p, 161, 493, 7, false);
		return;
	}
	else if (to_x == 161 && to_y == 493) // escada sul volta
	{
		teleportCreature(p, 161, 280, 7, false);
		return;
	}
	else if (to_x == 233 && to_y == 210) // saida ani
	{
		p->respawnID = 0;
		p->experience += 75000;
		int newlevel = getLevel(p->experience);
		updateLevel(p, newlevel);
		teleportCreature(p, 205, 206, 7, true);
		return;
	}
	else if (to_x == 207 && to_y == 234) // spectator ani
	{
		teleportCreature(p, 206, 209, 7, true);
		return;
	}
	else if (to_x == 123 && to_y == 14) // tp entrada death
	{
		if (p->access == 0 && p->level < 120)
		{
			NetworkMessage msg;
			msg.AddTextMessage(MSG_INFO, "You must have at least Level 120 to enter this room.");
			p->sendNetworkMessage(&msg);
		}
		else
			teleportCreature(p, 145, 22, 7, true);
		return;
	}
	else if (to_x == 145 && to_y == 23) // tp entrada volta death
	{
		teleportCreature(p, 123, 15, 7, true);
		return;
	}
	else if (to_x == 171 && to_y == 16) // buraco deserto
	{
		teleportCreature(p, 123, 27, 7, false);
		return;
	}
	else if (to_x == 123 && to_y == 27) // buraco deserto volta
	{
		teleportCreature(p, 171, 16, 7, false);
		return;
	}
	else if (to_x == 238 && to_y == 214) // saida demon quest
	{
		p->respawnID = 0;
		teleportCreature(p, 238, 221, 7, true);
		return;
	}
	else if (to_x == 249 && to_y == 194) // escada 1 demon quest
	{
		activateDemonQuest(1);
		teleportCreature(p, 265, 196, 7, false);
		return;
	}
	else if (to_x == 265 && to_y == 196) // escada 1 volta demon quest
	{
		teleportCreature(p, 249, 194, 7, false);
		return;
	}
	else if (to_x == 278 && to_y == 196) // escada 2 demon quest
	{
		activateDemonQuest(2);
		teleportCreature(p, 303, 197, 7, false);
		return;
	}
	else if (to_x == 303 && to_y == 197) // escada 2 volta demon quest
	{
		teleportCreature(p, 278, 196, 7, false);
		return;
	}
	else if (to_x == 320 && to_y == 186) // buraco 1 demon quest
	{
		teleportCreature(p, 293, 209, 7, false);
		return;
	}
	else if (to_x == 293 && to_y == 209) // buraco 1 volta demon quest
	{
		teleportCreature(p, 320, 186, 7, false);
		return;
	}
	else if (to_x == 303 && to_y == 209) // buraco 2 demon quest
	{
		teleportCreature(p, 327, 186, 7, false);
		return;
	}
	else if (to_x == 327 && to_y == 186) // buraco 2 volta demon quest
	{
		teleportCreature(p, 303, 209, 7, false);
		return;
	}
	else if (to_x == 256 && to_y == 208) // teleport 1 demon quest
	{
		activateDemonQuest(4);
		teleportCreature(p, 273, 214, 7, true);
		return;
	}
	else if (to_x == 279 && to_y == 211) // teleport 2 demon quest
	{
		teleportCreature(p, 327, 184, 7, true);
		return;
	}
	else if (to_x == 283 && to_y == 215) // buraco 3 demon quest
	{		
		activateDemonQuest(5);
		teleportCreature(p, 227, 239, 7, false);
		return;
	}
	else if (to_x == 227 && to_y == 239) // buraco 3 volta demon quest
	{
		teleportCreature(p, 283, 215, 7, false);
		return;
	}
	else if (to_x == 264 && to_y == 239) // teleport 3 demon quest
	{
		activateDemonQuest(6);
		teleportCreature(p, 259, 262, 7, true);
		return;
	}
	else if (to_x == 254 && to_y == 261) // teleport 4 demon quest
	{
		p->respawnID = 0;
		teleportCreature(p, 238, 220, 7, true);
		p->experience += 25000;
		int newlevel = getLevel(p->experience);
		updateLevel(p, newlevel);
		return;
	}
	else if (to_x == 397 && to_y == 20) // escada 1 kalt island
	{
		teleportCreature(p, 263, 14, 7, false);
		return;
	}
	else if (to_x == 263 && to_y == 14) // escada 1 volta kalt island
	{
		teleportCreature(p, 397, 20, 7, false);
		return;
	}
	else if (to_x == 404 && to_y == 20) // escada 2 kalt island
	{
		teleportCreature(p, 270, 14, 7, false);
		return;
	}
	else if (to_x == 270 && to_y == 14) // escada 2 volta kalt island
	{
		teleportCreature(p, 404, 20, 7, false);
		return;
	}
	else if (to_x == 494 && to_y == 18) // tp prisao
	{
		teleportCreature(p, 169, 235, 7, true);
		return;
	}
	else if (to_x == 111 && to_y == 216) // gm escada 
	{
		teleportCreature(p, 111, 192, 7, false);
		return;
	}
	else if (to_x == 111 && to_y == 192) // gm escada volta
	{
		teleportCreature(p, 111, 216, 7, false);
		return;
	}
	else if (to_x == 34 && to_y == 451) // escada 1 death quest
	{
		activateDeathQuest(1);
		teleportCreature(p, 36, 434, 7, false);
		return;
	}
	else if (to_x == 36 && to_y == 434) // escada 1 volta death quest
	{
		teleportCreature(p, 34, 451, 7, false);
		return;
	}
	else if (to_x == 42 && to_y == 373) // tp demon lord room
	{
		teleportCreature(p, 35, 349, 7, true);
		return;
	}
	else if (to_x == 16 && to_y == 203) // tp quartos death
	{
		activateDeathQuest(7);
		teleportCreature(p, 14, 175, 7, true);
		return;
	}
	else if (to_x == 17 && to_y == 151) // tp death room
	{
		teleportCreature(p, 33, 155, 7, true);
		return;
	}
	else if (to_x == 15 && to_y == 104) // tp saida death
	{
		p->respawnID = 0;
		p->light = mapTime;
		NetworkMessage msg;
		msg.AddTextMessage(MSG_INFO, "The curse is going away...");
		p->sendNetworkMessage(&msg);
		teleportCreature(p, 178, 38, 7, true);
		return;
	}
}

void Map::dotileTeleportExternal(Player* p, unsigned int to_x, unsigned int to_y)
{
	OTSYS_THREAD_LOCK(mapLock)
	dotileTeleport(p, to_x, to_y);
	OTSYS_THREAD_UNLOCK(mapLock)
}

void Map::creatureChallenge(Creature* creature)
{
	OTSYS_THREAD_LOCK(mapLock)
	
	std::vector<Creature*> list;
	getSpectators(Range(creature->pos, false), list);

	for(int i = 0; i < list.size(); ++i)
	{
		if (list[i]->isNPC() && (creature->access != 0 || (list[i]->getName() != "Demon" && list[i]->getName() != "Behemoth" && list[i]->getName() != "Demon Lord" && list[i]->getName() != "Death")) && canThrowItemTo(creature->pos, list[i]->pos))
			list[i]->setAttackedCreature(creature->getID());
	}

	OTSYS_THREAD_UNLOCK(mapLock)
}

void Map::InitMap()
{
	//return;
	OTSYS_THREAD_LOCK(mapLock)

	// Alex Murphy
	placeNpc("Alex Murphy", Position(165, 235, 7), 0);

	// dquest reset
	if (!dquest[0])
	{
		dquest[0] = true;
		Position pos[5];
		pos[0].x = 237;
		pos[0].y = 216;
		pos[0].z = 7;
		pos[1].x = 239;
		pos[1].y = 216;
		pos[1].z = 7;
		pos[2].x = 238;
		pos[2].y = 217;
		pos[2].z = 7;
		pos[3].x = 237;
		pos[3].y = 218;
		pos[3].z = 7;
		pos[4].x = 239;
		pos[4].y = 218;
		pos[4].z = 7;
		for (int i=0; i<5; i++)
			placeNpc("Fire Elemental", pos[i], 0);
	}

	// Captain Guybrush
	placeNpc("Captain Guybrush", Position(170, 197, 7), 0);
	// Captain Elane
	placeNpc("Captain Elaine", Position(178, 62, 7), 0);
	// Captain Lechuck
	placeNpc("Captain Lechuck", Position(377, 18, 7), 0);

	// Mr. jingles
	placeNpc("Mr. Jingles", Position(500, 8, 7), 0);

	// Delacroix
	placeNpc("Delacroix", Position(501, 10, 7), 0);

	// Miki
	placeNpc("Miki", Position(152, 207, 7), 0);

	OTSYS_THREAD_UNLOCK(mapLock)

	for (int i = 1001; i < 1029; i++)
		addEvent(makeTask((i-1001)*1000, std::bind2nd(std::mem_fun(&Map::checkRespawn), i)));
}

void Map::dotileButton(unsigned int x, unsigned int y, unsigned int z, bool activate)
{
	ItemVector::iterator iit;
	Tile* tile = getTile(x,y,z);

	if (x == 222 && y == 209)
		clearRespawn(1);
	else if (x == 36 && y == 404)
	{
		Position pos[12];
		pos[0].x = 16;
		pos[0].y = 400;
		pos[0].z = 7;
		pos[1].x = 22;
		pos[1].y = 400;
		pos[1].z = 7;
		pos[2].x = 16;
		pos[2].y = 408;
		pos[2].z = 7;
		pos[3].x = 22;
		pos[3].y = 408;
		pos[3].z = 7;
		pos[4].x = 29;
		pos[4].y = 399;
		pos[4].z = 7;
		pos[5].x = 43;
		pos[5].y = 399;
		pos[5].z = 7;
		pos[6].x = 29;
		pos[6].y = 409;
		pos[6].z = 7;
		pos[7].x = 43;
		pos[7].y = 409;
		pos[7].z = 7;
		pos[8].x = 56;
		pos[8].y = 408;
		pos[8].z = 7;
		pos[9].x = 50;
		pos[9].y = 408;
		pos[9].z = 7;
		pos[10].x = 50;
		pos[10].y = 400;
		pos[10].z = 7;
		pos[11].x = 56;
		pos[11].y = 400;
		pos[11].z = 7;
		if (activate)
		{
			for (int i = 0; i < 12; i++)
			{
				Tile* t = getTile(pos[i].x, pos[i].y, pos[i].z);
				t->addThing(new Item(1180));
			}
			if (deathQuest.fase2complete == false && getTile(19,404,7)->ground.getID() == 416 && getTile(53,404,7)->ground.getID() == 416)
			{
				deathQuest.fase2complete = true;
				Tile* t = getTile(36,398,7);
				for (iit = t->downItems.begin(); iit != t->downItems.end(); iit++)
				{
					if ((*iit)->getID() == 1232)
					{
						Item* item = (*iit);
						t->removeThing(item);
						delete item;
						break;
					}
				}
				creatureBroadcastTileUpdated(Position(36,398,7));
				activateDeathQuest(2);
			}
		}
		else
		{
			for (int i = 0; i < 12; i++)
			{
				Tile* t = getTile(pos[i].x, pos[i].y, pos[i].z);
				for (iit = t->downItems.begin(); iit != t->downItems.end(); iit++)
				{
					if ((*iit)->getID() == 1180)
					{
						Item* item = (*iit);
						t->removeThing(item);
						delete item;
						break;
					}
				}
			}
		}
		for (int i = 0; i < 12; i++)
			creatureBroadcastTileUpdated(pos[i]);
	}
	else if (x == 19 && y == 404)
	{
		if (activate && deathQuest.fase2complete == false && getTile(36,404,7)->ground.getID() == 416 && getTile(53,404,7)->ground.getID() == 416)
		{
			deathQuest.fase2complete = true;
			Tile* t = getTile(36,398,7);
			for (iit = t->downItems.begin(); iit != t->downItems.end(); iit++)
			{
				if ((*iit)->getID() == 1232)
				{
					Item* item = (*iit);
					t->removeThing(item);
					delete item;
					break;
				}
			}
			creatureBroadcastTileUpdated(Position(36,398,7));
			activateDeathQuest(2);
		}
	}
	else if (x == 53 && y == 404)
	{
		if (activate && deathQuest.fase2complete == false && getTile(36,404,7)->ground.getID() == 416 && getTile(19,404,7)->ground.getID() == 416)
		{
			deathQuest.fase2complete = true;
			Tile* t = getTile(36,398,7);
			for (iit = t->downItems.begin(); iit != t->downItems.end(); iit++)
			{
				if ((*iit)->getID() == 1232)
				{
					Item* item = (*iit);
					t->removeThing(item);
					delete item;
					break;
				}
			}
			creatureBroadcastTileUpdated(Position(36,398,7));
			activateDeathQuest(2);
		}
	}

}

void Map::doLever(Player* player, unsigned int x, unsigned int y, unsigned int z, bool state)
{
	OTSYS_THREAD_LOCK(mapLock)

	Tile* tlever = getTile(x,y,z);
	if (!tlever)
	{
		OTSYS_THREAD_UNLOCK(mapLock)
		return;
	}
	bool move = false;

	if (player)
	{
		if (state == false && x == 216 && y == 234 && (player->access !=0 || (player->pos.x == 215 && player->pos.y == 234))) // alavanca anni
		{
			activateAnnihilator();
			move = true;
		}
		else if (state == false && x == 255 && y == 224 && (player->access != 0 || (player->pos.x == 254 && player->pos.y == 224))) // alavanca dq
		{
			bool ativar = true;
			CreatureVector::iterator cit;
			if (player->access == 0)
			{
				for (int i = 0; i < 3; i++)
				{
					Tile* tile = getTile(252,223+i,7);
					if (tile) {
						if (tile->creatures.size() == 0)
						{
							ativar = false;
							break;
						}
					}
				}
			}
			if (ativar && player->access == 0)
			{
				for (int i = 0; i < 3; i++)
				{
					Tile* tile = getTile(253,223+i,7);
					if (tile) {
						if (tile->creatures.size() == 0)
						{
							ativar = false;
							break;
						}
					}
				}
			}
			if (!ativar)
			{
				NetworkMessage msg;
				msg.AddTextMessage(MSG_INFO, "All tiles must have players before activating Demon Quest.");
				player->sendNetworkMessage(&msg);
			}
			else
			{
				activateDemonQuest(0);
				move = true;
			}
		}
		else if (state == false && x == 145 && y == 18 && (player->access != 0 || (player->pos.x == 145 && player->pos.y == 19))) // alavanca death
		{
			bool ativar = true;
			CreatureVector::iterator cit;
			if (player->access == 0)
			{
				for (int i = 0; i < 3; i++)
				{
					Tile* tile = getTile(144+i,20,7);
					if (tile) {
						if (tile->creatures.size() == 0)
						{
							ativar = false;
							break;
						}
					}
				}
			}
			if (ativar && player->access == 0)
			{
				for (int i = 0; i < 3; i++)
				{
					Tile* tile = getTile(144+i,21,7);
					if (tile) {
						if (tile->creatures.size() == 0)
						{
							ativar = false;
							break;
						}
					}
				}
			}
			if (!ativar)
			{
				NetworkMessage msg;
				msg.AddTextMessage(MSG_INFO, "All tiles must have players before activating Death Quest.");
				player->sendNetworkMessage(&msg);
			}
			else
			{
				activateDeathQuest(0);
				move = true;
			}
		}
		else if (state == false && x == 268 && y == 261 && (player->pos.x == 267 || player->pos.x == 268) && player->pos.y == 262)
		{
			move = true;
			player->experience += 25000;
			int newlevel = getLevel(player->experience);
			updateLevel(player, newlevel);
			Tile* ptile = getTile(252,262,7);
			if (!ptile)
			{
				OTSYS_THREAD_UNLOCK(mapLock)
				return;
			}
			ItemVector::iterator iit;
			for (iit = ptile->topItems.begin(); iit != ptile->topItems.end(); iit++)
			{
				if ((*iit)->getID() == 1105)
				{
					Item* item = (*iit);
					ptile->removeThing(item);
					delete item;
					break;
				}
			}
			creatureBroadcastTileUpdated(Position(252,262,7));
		}
		else if (state == false && x == 30 && y == 493)
		{
			if (player->access != 0 || (getTile(30,494,7)->ground.getID() == 416 && getTile(38,494,7)->ground.getID() == 416 &&
			getTile(33,495,7)->ground.getID() == 416 && getTile(35,495,7)->ground.getID() == 416 &&
			getTile(34,496,7)->ground.getID() == 416 && getTile(33,497,7)->ground.getID() == 416 &&
			getTile(35,497,7)->ground.getID() == 416)) {
				deathQuest.room1lever1 = true;
				move = true;
				if (deathQuest.room1lever2)
				{
					deathQuest.room1gates = true;
					getTile(29,496,7)->addThing(new Item(1125));
					getTile(34,492,7)->addThing(new Item(1125));
					getTile(39,496,7)->addThing(new Item(1125));
					creatureBroadcastTileUpdated(Position(29,496,7));
					creatureBroadcastTileUpdated(Position(34,492,7));
					creatureBroadcastTileUpdated(Position(39,496,7));
				}
			}
		}				
		else if (state == false && x == 38 && y == 493)
		{
			if (player->access != 0 || (getTile(30,494,7)->ground.getID() == 416 && getTile(38,494,7)->ground.getID() == 416 &&
			getTile(33,495,7)->ground.getID() == 416 && getTile(35,495,7)->ground.getID() == 416 &&
			getTile(34,496,7)->ground.getID() == 416 && getTile(33,497,7)->ground.getID() == 416 &&
			getTile(35,497,7)->ground.getID() == 416)) {
				deathQuest.room1lever2 = true;
				move = true;
				if (deathQuest.room1lever1)
				{				
					deathQuest.room1gates = true;
					getTile(29,496,7)->addThing(new Item(1125));
					getTile(34,492,7)->addThing(new Item(1125));
					getTile(39,496,7)->addThing(new Item(1125));
					creatureBroadcastTileUpdated(Position(29,496,7));
					creatureBroadcastTileUpdated(Position(34,492,7));
					creatureBroadcastTileUpdated(Position(39,496,7));
				}
			}
		} // sala 1
		else if (state == false && x == 3 && y == 449)
		{
			getTile(8, 449, 7)->addThing(new Item(1180));
			creatureBroadcastTileUpdated(Position(8,449,7));
			deathQuest.room2lever1 = true;
			move = true;
			if (deathQuest.room2lever1 && deathQuest.room2lever2 && deathQuest.room2lever3 && deathQuest.room2lever4)
			{
				ItemVector::iterator iit;
				Tile* t = getTile(18,454,7);
				for (iit = t->downItems.begin(); iit != t->downItems.end(); iit++)
				{
					if ((*iit)->getID() == 1231)
					{
						Item* item = (*iit);
						t->removeThing(item);
						delete item;
						creatureBroadcastTileUpdated(Position(18,454,7));
						break;
					}
				}
			}
		}
		else if (state == false && x == 17 && y == 449)
		{
			getTile(11, 449, 7)->addThing(new Item(1180));
			creatureBroadcastTileUpdated(Position(11,449,7));
			deathQuest.room2lever2 = true;
			move = true;
			if (deathQuest.room2lever1 && deathQuest.room2lever2 && deathQuest.room2lever3 && deathQuest.room2lever4)
			{
				ItemVector::iterator iit;
				Tile* t = getTile(18,454,7);
				for (iit = t->downItems.begin(); iit != t->downItems.end(); iit++)
				{
					if ((*iit)->getID() == 1231)
					{
						Item* item = (*iit);
						t->removeThing(item);
						delete item;
						creatureBroadcastTileUpdated(Position(18,454,7));
						break;
					}
				}
			}
		}
		else if (state == false && x == 3 && y == 458)
		{
			getTile(8, 458, 7)->addThing(new Item(1180));
			creatureBroadcastTileUpdated(Position(8,458,7));
			deathQuest.room2lever3 = true;
			move = true;
			if (deathQuest.room2lever1 && deathQuest.room2lever2 && deathQuest.room2lever3 && deathQuest.room2lever4)
			{
				ItemVector::iterator iit;
				Tile* t = getTile(18,454,7);
				for (iit = t->downItems.begin(); iit != t->downItems.end(); iit++)
				{
					if ((*iit)->getID() == 1231)
					{
						Item* item = (*iit);
						t->removeThing(item);
						delete item;
						creatureBroadcastTileUpdated(Position(18,454,7));
						break;
					}
				}
			}
		}
		else if (state == false && x == 17 && y == 458)
		{
			getTile(11, 458, 7)->addThing(new Item(1180));
			creatureBroadcastTileUpdated(Position(11,458,7));
			deathQuest.room2lever4 = true;
			move = true;
			if (deathQuest.room2lever1 && deathQuest.room2lever2 && deathQuest.room2lever3 && deathQuest.room2lever4)
			{
				ItemVector::iterator iit;
				Tile* t = getTile(18,454,7);
				for (iit = t->downItems.begin(); iit != t->downItems.end(); iit++)
				{
					if ((*iit)->getID() == 1231)
					{
						Item* item = (*iit);
						t->removeThing(item);
						delete item;
						creatureBroadcastTileUpdated(Position(18,454,7));
						break;
					}
				}
			}
		} // sala 2
		else if (state == false && x == 27 && y == 469)
		{
			getTile(32, 469, 7)->addThing(new Item(1180));
			creatureBroadcastTileUpdated(Position(32,469,7));
			deathQuest.room3lever1 = true;
			move = true;
			if (deathQuest.room3lever1 && deathQuest.room3lever2 && deathQuest.room3lever3 && deathQuest.room3lever4)
			{
				ItemVector::iterator iit;
				Tile* t = getTile(34,468,7);
				for (iit = t->downItems.begin(); iit != t->downItems.end(); iit++)
				{
					if ((*iit)->getID() == 1232)
					{
						Item* item = (*iit);
						t->removeThing(item);
						delete item;
						creatureBroadcastTileUpdated(Position(34,468,7));
						break;
					}
				}
			}
		}
		else if (state == false && x == 41 && y == 469)
		{
			getTile(37, 469, 7)->addThing(new Item(1180));
			creatureBroadcastTileUpdated(Position(37,469,7));
			deathQuest.room3lever2 = true;
			move = true;
			if (deathQuest.room3lever1 && deathQuest.room3lever2 && deathQuest.room3lever3 && deathQuest.room3lever4)
			{
				ItemVector::iterator iit;
				Tile* t = getTile(34,468,7);
				for (iit = t->downItems.begin(); iit != t->downItems.end(); iit++)
				{
					if ((*iit)->getID() == 1232)
					{
						Item* item = (*iit);
						t->removeThing(item);
						delete item;
						creatureBroadcastTileUpdated(Position(34,468,7));
						break;
					}
				}
			}
		}
		else if (state == false && x == 27 && y == 478)
		{
			getTile(32, 478, 7)->addThing(new Item(1180));
			creatureBroadcastTileUpdated(Position(32,478,7));
			deathQuest.room3lever3 = true;
			move = true;
			if (deathQuest.room3lever1 && deathQuest.room3lever2 && deathQuest.room3lever3 && deathQuest.room3lever4)
			{
				ItemVector::iterator iit;
				Tile* t = getTile(34,468,7);
				for (iit = t->downItems.begin(); iit != t->downItems.end(); iit++)
				{
					if ((*iit)->getID() == 1232)
					{
						Item* item = (*iit);
						t->removeThing(item);
						delete item;
						creatureBroadcastTileUpdated(Position(34,468,7));
						break;
					}
				}
			}
		}
		else if (state == false && x == 41 && y == 478)
		{
			getTile(37, 478, 7)->addThing(new Item(1180));
			creatureBroadcastTileUpdated(Position(37,478,7));
			deathQuest.room3lever4 = true;
			move = true;
			if (deathQuest.room3lever1 && deathQuest.room3lever2 && deathQuest.room3lever3 && deathQuest.room3lever4)
			{
				ItemVector::iterator iit;
				Tile* t = getTile(34,468,7);
				for (iit = t->downItems.begin(); iit != t->downItems.end(); iit++)
				{
					if ((*iit)->getID() == 1232)
					{
						Item* item = (*iit);
						t->removeThing(item);
						delete item;
						creatureBroadcastTileUpdated(Position(34,468,7));
						break;
					}
				}
			}
		} // sala 3
		else if (state == false && x == 50 && y == 449)
		{
			getTile(52, 449, 7)->addThing(new Item(1180));
			creatureBroadcastTileUpdated(Position(52,449,7));
			deathQuest.room4lever1 = true;
			move = true;
			if (deathQuest.room4lever1 && deathQuest.room4lever2 && deathQuest.room4lever3 && deathQuest.room4lever4)
			{
				ItemVector::iterator iit;
				Tile* t = getTile(49,454,7);
				for (iit = t->downItems.begin(); iit != t->downItems.end(); iit++)
				{
					if ((*iit)->getID() == 1231)
					{
						Item* item = (*iit);
						t->removeThing(item);
						delete item;
						creatureBroadcastTileUpdated(Position(49,454,7));
						break;
					}
				}
			}
		}
		else if (state == false && x == 64 && y == 449)
		{
			getTile(62, 449, 7)->addThing(new Item(1180));
			creatureBroadcastTileUpdated(Position(62,449,7));
			deathQuest.room4lever2 = true;
			move = true;
			if (deathQuest.room4lever1 && deathQuest.room4lever2 && deathQuest.room4lever3 && deathQuest.room4lever4)
			{
				ItemVector::iterator iit;
				Tile* t = getTile(49,454,7);
				for (iit = t->downItems.begin(); iit != t->downItems.end(); iit++)
				{
					if ((*iit)->getID() == 1231)
					{
						Item* item = (*iit);
						t->removeThing(item);
						delete item;
						creatureBroadcastTileUpdated(Position(49,454,7));
						break;
					}
				}
			}
		}
		else if (state == false && x == 50 && y == 458)
		{
			getTile(52, 458, 7)->addThing(new Item(1180));
			creatureBroadcastTileUpdated(Position(52,458,7));
			deathQuest.room4lever3 = true;
			move = true;
			if (deathQuest.room4lever1 && deathQuest.room4lever2 && deathQuest.room4lever3 && deathQuest.room4lever4)
			{
				ItemVector::iterator iit;
				Tile* t = getTile(49,454,7);
				for (iit = t->downItems.begin(); iit != t->downItems.end(); iit++)
				{
					if ((*iit)->getID() == 1231)
					{
						Item* item = (*iit);
						t->removeThing(item);
						delete item;
						creatureBroadcastTileUpdated(Position(49,454,7));
						break;
					}
				}
			}
		}
		else if (state == false && x == 64 && y == 458)
		{
			getTile(62, 458, 7)->addThing(new Item(1180));
			creatureBroadcastTileUpdated(Position(62,458,7));
			deathQuest.room4lever4 = true;
			move = true;
			if (deathQuest.room4lever1 && deathQuest.room4lever2 && deathQuest.room4lever3 && deathQuest.room4lever4)
			{
				ItemVector::iterator iit;
				Tile* t = getTile(49,454,7);
				for (iit = t->downItems.begin(); iit != t->downItems.end(); iit++)
				{
					if ((*iit)->getID() == 1231)
					{
						Item* item = (*iit);
						t->removeThing(item);
						delete item;
						creatureBroadcastTileUpdated(Position(49,454,7));
						break;
					}
				}
			}
		}
		else if (state == false && x == 33 && y == 150 && (player->access !=0 || (player->pos.x == 33 && player->pos.y == 151))) // sala pre-king
		{
			char count = 1;
			CreatureVector::iterator cit;
			if (player->access == 0)
			{
				for (int i = 0; i < 3; i++)
				{
					Tile* tile = getTile(32+i,152,7);
					if (tile && tile->creatures.size() > 0)
						count++;
				}
				for (int i = 0; i < 3; i++)
				{
					Tile* tile = getTile(32+i,153,7);
					if (tile && tile->creatures.size() == 0)
						count++;
				}
			}
			bool ativar = (respawnCount(10)+respawnCount(11) <= count);
			if (!ativar)
			{
				NetworkMessage msg;
				msg.AddTextMessage(MSG_INFO, "All players must be here to activate the lever.");
				player->sendNetworkMessage(&msg);
			}
			else
			{
				move = true;
				activateDeathQuest(8);
			}
		}

		if (move)
		{
			ItemVector::iterator iit;
			while (tlever->getItemCount((state ? 1370 : 1369)))
			{
				for (iit = tlever->downItems.begin(); iit != tlever->downItems.end(); iit++)
				{
					if ((*iit)->getID() == (state ? 1370 : 1369))
					{
						Item* item = (*iit);
						tlever->removeThing(item);
						delete item;
						break;
					}
				}
			}
			if (tlever->getItemCount((state ? 1369 : 1370)) == 0)
				tlever->addThing(new Item((state ? 1369 : 1370)));
			creatureBroadcastTileUpdated(Position(x,y,z));
		}
	}
	else
	{
		ItemVector::iterator iit;
		for (iit = tlever->downItems.begin(); iit != tlever->downItems.end(); iit++)
		{
			if ((*iit)->getID() == (state ? 1369 : 1370))
			{
				Item* item = (*iit);
				tlever->removeThing(item);
				delete item;
				break;
			}
		}
		tlever->addThing(new Item((state ? 1370 : 1369)));
		creatureBroadcastTileUpdated(Position(x,y,z));
	}

	OTSYS_THREAD_UNLOCK(mapLock)
}

bool Map::placeNpc(const char* name, Position pos, int respawnid)
{
	Npc *npc = new Npc(name, (Map*)this);
	if(!npc->isLoaded()){
		delete npc;
		return false;
	}
	else
	{
		// Set the NPC pos
		npc->pos.x = pos.x;
		npc->pos.y = pos.y;
		npc->pos.z = pos.z;
		npc->respawnID = respawnid;
		// Place the npc
		return placeCreature(npc);
	}
}

bool Map::respawnIsVisible(Position pos)
{
	std::map<long, Creature*>::iterator pit;
	for (pit = playersOnline.begin(); pit != playersOnline.end(); pit++)
	{
		Player* player = dynamic_cast<Player*>(pit->second);
		if (player && player->access == 0 && 
			std::abs(player->pos.x - pos.x) <= 8 && std::abs(player->pos.y-pos.y) <= 8)
			return true;
	}
	return false;
}

void Map::activateDeathQuest(int id)
{
	OTSYS_THREAD_LOCK(mapLock)
	if (id == -1)
	{
		std::map<long, Creature*>::iterator pit;
		NetworkMessage msg;
		msg.AddTextMessage((MessageClasses)16, "GM: Death Quest reset");
		for (pit = playersOnline.begin(); pit != playersOnline.end(); pit++)
		{
			Player* p = dynamic_cast<Player*>(pit->second);
			if (p && p->access!=0) p->sendNetworkMessage(&msg);
		}
		for (int i = 100; i < 117; i++)
			clearRespawn(i);
		ItemVector::iterator iit;
		Tile* tile = getTile(145,18,7);
		for (iit = tile->downItems.begin(); iit != tile->downItems.end(); iit++)
		{
			if ((*iit)->getID() == 1370)
			{
				Item* item = (*iit);
				tile->removeThing(item);
				delete item;
				tile->addThing(new Item(1369));
				break;
			}
		}
		creatureBroadcastTileUpdated(Position(145,18,7));		
	}
	else if (id == 0)
	{
		deathQuest.room1gate1count = 0;
		deathQuest.room1gate2count = 0;
		deathQuest.room1gate3count = 0;
		deathQuest.room1gates = false;
		deathQuest.room1lever1 = false;
		deathQuest.room1lever2 = false;
		deathQuest.room2lever1 = false;
		deathQuest.room2lever2 = false;
		deathQuest.room2lever3 = false;
		deathQuest.room2lever4 = false;
		deathQuest.room3lever1 = false;
		deathQuest.room3lever2 = false;
		deathQuest.room3lever3 = false;
		deathQuest.room3lever4 = false;
		deathQuest.room4lever1 = false;
		deathQuest.room4lever2 = false;
		deathQuest.room4lever3 = false;
		deathQuest.room4lever4 = false;
		deathQuest.fase1complete = false;
		deathQuest.fase2complete = false;
		deathQuest.fase3complete = false;
		deathQuest.corridorInUse = false;
		deathQuest.fase4complete = false;
		deathQuest.numquartos = 0;
		deathQuest.fase5complete = false;
		deathQuest.fasequartos = false;
		deathQuest.id4 = false;
		deathQuest.allrooms = false;
		deathQuest.numsalas = 0;
		deathQuest.fase6complete = false;

		if (deathQuest.barril == false)
		{
			deathQuest.barril = true;
			Item* barril = new Item(1320);
			getTile(33,399,7)->addThing(barril);
			deathQuest.barril1 = barril;
			barril = new Item(1320);
			getTile(34,399,7)->addThing(barril);
			deathQuest.barril2 = barril;
			barril = new Item(1320);
			getTile(38,399,7)->addThing(barril);
			deathQuest.barril3 = barril;
			barril = new Item(1320);
			getTile(39,399,7)->addThing(barril);
			deathQuest.barril4 = barril;
		}
		else
		{
			Item* barril = deathQuest.barril1;
			Tile* fromTile = getTile(barril->pos.x,barril->pos.y,barril->pos.z);
			fromTile->removeThing(barril);
			if (fromTile->ground.getID() == 416)
			{
				fromTile->ground.setID(417);
				dotileButton(barril->pos.x, barril->pos.y, barril->pos.z, false);
			}
			barril->pos.x = 33;
			barril->pos.y = 399;
			getTile(33,399,7)->addThing(barril);
			barril = deathQuest.barril2;
			fromTile = getTile(barril->pos.x,barril->pos.y,barril->pos.z);
			fromTile->removeThing(barril);
			if (fromTile->ground.getID() == 416)
			{
				fromTile->ground.setID(417);
				dotileButton(barril->pos.x, barril->pos.y, barril->pos.z, false);
			}
			barril->pos.x = 34;
			barril->pos.y = 399;
			getTile(34,399,7)->addThing(barril);
			barril = deathQuest.barril3;
			fromTile = getTile(barril->pos.x,barril->pos.y,barril->pos.z);
			fromTile->removeThing(barril);
			if (fromTile->ground.getID() == 416)
			{
				fromTile->ground.setID(417);
				dotileButton(barril->pos.x, barril->pos.y, barril->pos.z, false);
			}
			barril->pos.x = 38;
			barril->pos.y = 399;
			getTile(38,399,7)->addThing(barril);
			barril = deathQuest.barril4;
			fromTile = getTile(barril->pos.x,barril->pos.y,barril->pos.z);
			fromTile->removeThing(barril);
			if (fromTile->ground.getID() == 416)
			{
				fromTile->ground.setID(417);
				dotileButton(barril->pos.x, barril->pos.y, barril->pos.z, false);
			}
			barril->pos.x = 39;
			barril->pos.y = 399;
			getTile(39,399,7)->addThing(barril);
		}

		doLever(NULL, 30, 493, 7, false);
		doLever(NULL, 38, 493, 7, false);
		doLever(NULL, 3, 449, 7, false);
		doLever(NULL, 17, 449, 7, false);
		doLever(NULL, 3, 458, 7, false);
		doLever(NULL, 17, 458, 7, false);
		doLever(NULL, 27, 469, 7, false);
		doLever(NULL, 27, 478, 7, false);
		doLever(NULL, 41, 469, 7, false);
		doLever(NULL, 41, 478, 7, false);
		doLever(NULL, 50, 449, 7, false);
		doLever(NULL, 64, 449, 7, false);
		doLever(NULL, 50, 458, 7, false);
		doLever(NULL, 64, 458, 7, false);
		doLever(NULL, 33, 150, 7, false);

		ItemVector::iterator iit;
		Tile* tile = getTile(29,496,7);
		for (iit = tile->topItems.begin(); iit != tile->topItems.end(); iit++)
		{
			if ((*iit)->getID() == 1125)
			{
				Item* item = (*iit);
				tile->removeThing(item);
				delete item;
				break;
			}
		}
		tile = getTile(34,492,7);
		for (iit = tile->topItems.begin(); iit != tile->topItems.end(); iit++)
		{
			if ((*iit)->getID() == 1125)
			{
				Item* item = (*iit);
				tile->removeThing(item);
				delete item;
				break;
			}
		}
		tile = getTile(39,496,7);
		for (iit = tile->topItems.begin(); iit != tile->topItems.end(); iit++)
		{
			if ((*iit)->getID() == 1125)
			{
				Item* item = (*iit);
				tile->removeThing(item);
				delete item;
				break;
			}
		}
		tile = getTile(18, 454, 7);
		if (tile->getItemCount(1231) == 0)
			tile->addThing(new Item(1231));
		tile = getTile(34, 468, 7);
		if (tile->getItemCount(1232) == 0)
			tile->addThing(new Item(1232));
		tile = getTile(49, 454, 7);
		if (tile->getItemCount(1231) == 0)
			tile->addThing(new Item(1231));

		Position pos[12];
		pos[0].x = 8;
		pos[0].y = 449;
		pos[0].z = 7;
		pos[1].x = 11;
		pos[1].y = 449;
		pos[1].z = 7;
		pos[2].x = 8;
		pos[2].y = 458;
		pos[2].z = 7;
		pos[3].x = 11;
		pos[3].y = 458;
		pos[3].z = 7;
		pos[4].x = 32;
		pos[4].y = 469;
		pos[4].z = 7;
		pos[5].x = 37;
		pos[5].y = 469;
		pos[5].z = 7;
		pos[6].x = 32;
		pos[6].y = 478;
		pos[6].z = 7;
		pos[7].x = 37;
		pos[7].y = 478;
		pos[7].z = 7;
		pos[8].x = 52;
		pos[8].y = 449;
		pos[8].z = 7;
		pos[9].x = 62;
		pos[9].y = 449;
		pos[9].z = 7;
		pos[10].x = 52;
		pos[10].y = 458;
		pos[10].z = 7;
		pos[11].x = 62;
		pos[11].y = 458;
		pos[11].z = 7;
		for (int i = 0; i < 12; i++)
		{
			Tile* t = getTile(pos[i].x, pos[i].y, pos[i].z);
			for (iit = t->downItems.begin(); iit != t->downItems.end(); iit++)
			{
				if ((*iit)->getID() == 1180)
				{
					Item* item = (*iit);
					t->removeThing(item);
					delete item;
					break;
				}
			}
		}

		for (int y = 384; y < 398; y++)
		{
			tile = getTile(35,y,7);
			for (iit = tile->downItems.begin(); iit != tile->downItems.end(); iit++)
			{
				if ((*iit)->getID() == 1180)
				{
					Item* item = (*iit);
					tile->removeThing(item);
					delete item;
					break;
				}
			}
		}
		for (int y = 384; y < 398; y++)
		{
			tile = getTile(37,y,7);
			for (iit = tile->downItems.begin(); iit != tile->downItems.end(); iit++)
			{
				if ((*iit)->getID() == 1180)
				{
					Item* item = (*iit);
					tile->removeThing(item);
					delete item;
					break;
				}
			}
		}

		placeNpc("Demon", Position(10, 453, 7), 100); // gate 1
		placeNpc("Priestess", Position(5, 451, 7), 100);
		placeNpc("Priestess", Position(14, 451, 7), 100);
		placeNpc("Priestess", Position(6, 456, 7), 100);
		placeNpc("Priestess", Position(14, 456, 7), 100);
		placeNpc("Demon", Position(34, 473, 7), 100); // gate 2
		placeNpc("Priestess", Position(29, 471, 7), 100);
		placeNpc("Priestess", Position(39, 471, 7), 100);
		placeNpc("Priestess", Position(29, 476, 7), 100);
		placeNpc("Priestess", Position(39, 476, 7), 100);
		placeNpc("Demon", Position(57, 453, 7), 100); // gate 3
		placeNpc("Priestess", Position(53, 451, 7), 100);
		placeNpc("Priestess", Position(61, 451, 7), 100);
		placeNpc("Priestess", Position(53, 456, 7), 100);
		placeNpc("Priestess", Position(61, 456, 7), 100);

		CreatureVector::iterator cit;
		for (int i = 0; i < 3; i++)
		{
			Tile* tile = getTile(144+i,20,7);
			if (tile) {
				if (tile->creatures.size() == 0)
					continue;
				for (cit = tile->creatures.begin(); cit != tile->creatures.end(); cit++)
				{
					Player* p = dynamic_cast<Player*>((*cit));
					if (p)
					{
						p->respawnID = 10;
						p->light = 0x00;
						NetworkMessage msg;
						msg.AddTextMessage(MSG_INFO, "A curse has affected your eyes...");
						p->sendNetworkMessage(&msg);
						teleportCreature(p, 33+i, 504, 7,true);
						break;
					}
				}
			}
		}
		for (int i = 0; i < 3; i++)
		{
			Tile* tile = getTile(144+i,21,7);
			if (tile) {
				if (tile->creatures.size() == 0)
					continue;
				for (cit = tile->creatures.begin(); cit != tile->creatures.end(); cit++)
				{
					Player* p = dynamic_cast<Player*>((*cit));
					if (p)
					{
						p->respawnID = 10;
						p->light = 0x00;
						NetworkMessage msg;
						msg.AddTextMessage(MSG_INFO, "A curse has affected your eyes...");
						p->sendNetworkMessage(&msg);
						teleportCreature((*cit), 33+i, 505, 7,true);
						break;
					}
				}
			}
		}
		tile = getTile(145,19,7);
		if (tile) {
			if (tile->creatures.size() != 0)
			{
				for (cit = tile->creatures.begin(); cit != tile->creatures.end(); cit++)
				{
					Player* p = dynamic_cast<Player*>((*cit));
					if (p)
					{
						p->respawnID = 10;
						p->light = 0x00;
						NetworkMessage msg;
						msg.AddTextMessage(MSG_INFO, "A curse has affected your eyes...");
						p->sendNetworkMessage(&msg);
						teleportCreature((*cit), 34, 503, 7,true);
						break;
					}
				}
			}
		}
		addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 10)));
		std::map<long, Creature*>::iterator pit;
		NetworkMessage msg;
		msg.AddTextMessage((MessageClasses)16, "Death Quest is running!");
		for (pit = playersOnline.begin(); pit != playersOnline.end(); pit++)
		{
			Player* p = dynamic_cast<Player*>(pit->second);
			if (p) p->sendNetworkMessage(&msg);
		}
	}
	
	else if (id == 1 && deathQuest.fase1complete == false)
	{
		deathQuest.fase1complete = true;
		Tile* tile = getTile(36, 398, 7);
		if (tile->getItemCount(1232) == 0)
			tile->addThing(new Item(1232));
		placeNpc("Demon Skeleton", Position(35, 434, 7), 101);
		placeNpc("Demon Skeleton", Position(37, 434, 7), 101);
		placeNpc("Demon Skeleton", Position(36, 435, 7), 101);
		placeNpc("Ghoul", Position(33, 432, 7), 101);
		placeNpc("Ghoul", Position(40, 428, 7), 101);
		placeNpc("Ghoul", Position(31, 428, 7), 101);
		placeNpc("Necromancer", Position(34, 428, 7), 101);
		placeNpc("Necromancer", Position(38, 429, 7), 101);
		placeNpc("Necromancer", Position(41, 434, 7), 101);
		placeNpc("Vampire", Position(36, 431, 7), 101);
		placeNpc("Vampire", Position(30, 434, 7), 101);
		placeNpc("Vampire", Position(36, 428, 7), 101);
		placeNpc("Necromancer", Position(36, 423, 7), 101);
		placeNpc("Necromancer", Position(37, 414, 7), 101);
		placeNpc("Priestess", Position(32, 404, 7), 101);
		placeNpc("Priestess", Position(36, 405, 7), 101);
		placeNpc("Priestess", Position(39, 404, 7), 101);
		placeNpc("Priestess", Position(36, 401, 7), 101);
		placeNpc("Priestess", Position(27, 404, 7), 101);
		placeNpc("Priestess", Position(45, 404, 7), 101);
		placeNpc("Mummy", Position(19, 406, 7), 101);
		placeNpc("Mummy", Position(19, 402, 7), 101);
		placeNpc("Demon", Position(19, 404, 7), 101);
		placeNpc("Mummy", Position(53, 406, 7), 101);
		placeNpc("Mummy", Position(53, 402, 7), 101);
		placeNpc("Demon", Position(53, 404, 7), 101);
	}
	else if (id == 2)
	{
		ItemVector::iterator iit;
		Tile* tile = getTile(42, 373, 7);
		for (iit = tile->topItems.begin(); iit != tile->topItems.end(); iit++)
		{
			if ((*iit)->getID() == 1125)
			{
				Item* item = (*iit);
				tile->removeThing(item);
				delete item;
				break;
			}
		}
		placeNpc("Demon", Position(33, 372, 7), 102);
		placeNpc("Demon", Position(39, 372, 7), 102);
		placeNpc("Demon Lord", Position(36, 372, 7), 103);
		addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 103)));
	}
	else if (id == 3)
	{
		placeNpc("John Coffey", Position(35, 292, 7), 104);

		for (int y = 311; y < 324; y+=2)
		{
            placeNpc("Death Sniper", Position(29,y,7), 104);
			if (y < 323)
				placeNpc("Death Sniper", Position(40,y+1,7), 104);
		}

		Tile* t = getTile(42,373,7);
		if (t->getItemCount(1125) == 0)
			t->addThing(new Item(1125));
		t = getTile(35,343,7);
		if (t->getItemCount(1125) == 0)
			t->addThing(new Item(1125));
		creatureBroadcastTileUpdated(Position(42,373,7));
	}
	else if (id == 4)
	{
		if (deathQuest.id4 == false)
		{
			deathQuest.id4 = true;
			Tile* tile = getTile(10,253,7);
			if (tile->getItemCount(1125) == 0)
				tile->addThing(new Item(1125));
			tile = getTile(21,253,7);
			if (tile->getItemCount(1125) == 0)
				tile->addThing(new Item(1125));
			tile = getTile(35,253,7);
			if (tile->getItemCount(1125) == 0)
				tile->addThing(new Item(1125));
			tile = getTile(48,253,7);
			if (tile->getItemCount(1125) == 0)
				tile->addThing(new Item(1125));
			tile = getTile(63,253,7);
			if (tile->getItemCount(1125) == 0)
				tile->addThing(new Item(1125));
			tile = getTile(80,253,7);
			if (tile->getItemCount(1125) == 0)
				tile->addThing(new Item(1125));
			tile = getTile(99,253,7);
			if (tile->getItemCount(1125) == 0)
				tile->addThing(new Item(1125));
		}
		if (deathQuest.allrooms == true)
		{
			placeNpc("Demon", Position(10,242,7), 105);
			placeNpc("Demon", Position(11,242,7), 105);
			placeNpc("Demon", Position(21,242,7), 106);
			placeNpc("Demon", Position(22,242,7), 106);
			placeNpc("Demon", Position(35,242,7), 107);
			placeNpc("Demon", Position(36,242,7), 107);
			placeNpc("Demon", Position(48,242,7), 108);
			placeNpc("Demon", Position(49,242,7), 108);
			placeNpc("Demon", Position(63,242,7), 109);
			placeNpc("Demon", Position(64,242,7), 109);
			placeNpc("Demon", Position(80,242,7), 110);
			placeNpc("Demon", Position(81,242,7), 110);
			placeNpc("Demon", Position(99,242,7), 111);
			placeNpc("Demon", Position(100,242,7), 111);
			addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 105)));
			addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 106)));
			addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 107)));
			addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 108)));
			addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 109)));
			addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 110)));
			addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 111)));
		}
	}
	else if (id == 5 && deathQuest.fase4complete == false)
	{
		deathQuest.fase4complete = true;
		ItemVector::iterator iit;
		for (int x = 8; x <= 32; x+=4)
		{
			Tile* t = getTile(x, 227, 7);
			for (iit = t->topItems.begin(); iit != t->topItems.end(); iit++)
			{
				if ((*iit)->getID() == 1013)
				{
					Item* item = (*iit);
					t->removeThing(item);
					delete item;
					break;
				}
			}
			if (t->getItemCount(1011) == 0)
				getTile(x,227,7)->addThing(new Item(1011));
		}
		placeNpc("Demon", Position(9,212,7), 112);
		placeNpc("Demon", Position(9,216,7), 112);
		placeNpc("Demon", Position(23,212,7), 112);
		placeNpc("Demon", Position(23,216,7), 112);
		placeNpc("Death Guard", Position(9,214,7), 112);
		placeNpc("Death Guard", Position(23,214,7), 112);
		placeNpc("Demon Skeleton", Position(12,201,7), 112);
		placeNpc("Demon Skeleton", Position(16,201,7), 112);
		placeNpc("Demon Skeleton", Position(20,201,7), 112);
		placeNpc("Demon Skeleton", Position(12,205,7), 112);
		placeNpc("Demon Skeleton", Position(16,207,7), 112);
		placeNpc("Demon Skeleton", Position(20,205,7), 112);
		placeNpc("Ghoul", Position(12,203,7), 112);
		placeNpc("Ghoul", Position(14,203,7), 112);
		placeNpc("Ghoul", Position(18,203,7), 112);
		placeNpc("Ghoul", Position(20,203,7), 112);
		placeNpc("Ghoul", Position(13,206,7), 112);
		placeNpc("Ghoul", Position(18,206,7), 112);
	}
	else if (id == 6 && deathQuest.fasequartos == false)
	{
		deathQuest.fasequartos = true;
		ItemVector::iterator iit;
		for (int x = 8; x <= 32; x+=4)
		{
			Tile* t = getTile(x, 227, 7);
			for (iit = t->topItems.begin(); iit != t->topItems.end(); iit++)
			{
				if ((*iit)->getID() == 1011)
				{
					Item* item = (*iit);
					t->removeThing(item);
					delete item;
					break;
				}
			}
			getTile(x,227,7)->addThing(new Item(1013));
			creatureBroadcastTileUpdated(Position(x,227,7));
		}
	}
	else if (id == 7 && deathQuest.fase5complete == false)
	{
		deathQuest.fase5complete = true;
		ItemVector::iterator iit;
		Tile* t = getTile(17, 151, 7);
		for (iit = t->topItems.begin(); iit != t->topItems.end(); iit++)
		{
			if ((*iit)->getID() == 1125)
			{
				Item* item = (*iit);
				t->removeThing(item);
				delete item;
				break;
			}
		}
		placeNpc("Death", Position(14,160,7), 113);
		for (int y = 154; y < 165; y+=2)
		{
			placeNpc("Mummy", Position(10,y,7), 114);
			placeNpc("Mummy", Position(18,y+1,7), 114);
		}
		addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 113)));
	}
	else if (id == 8)
	{
		deathQuest.fase6complete = true;
		Tile* tile = getTile(16,124,7);
		if (tile->getItemCount(1232) == 0)
			tile->addThing(new Item(1232));
		tile = getTile(20,118,7);
		if (tile->getItemCount(1232) == 0)
			tile->addThing(new Item(1232));
		tile = getTile(21,118,7);
		if (tile->getItemCount(1232) == 0)
			tile->addThing(new Item(1232));

		placeNpc("Demon", Position(15,131,7), 115);
		placeNpc("Demon", Position(16,131,7), 115);
		placeNpc("Demon", Position(17,131,7), 115);
		placeNpc("Demon", Position(11,125,7), 115);
		placeNpc("Demon", Position(11,126,7), 115);
		placeNpc("Demon", Position(11,127,7), 115);
		placeNpc("Demon", Position(21,125,7), 115);
		placeNpc("Demon", Position(21,126,7), 115);
		placeNpc("Demon", Position(21,127,7), 115);
		placeNpc("Death King", Position(15,119,7), 116);
		placeNpc("Death Queen", Position(17,119,7), 116);
		addEvent(makeTask(2000, std::bind2nd(std::mem_fun(&Map::checkRespawn), 115)));

		CreatureVector::iterator cit;
		for (int i = 0; i < 3; i++)
		{
			Tile* tile = getTile(32+i,152,7);
			if (tile) {
				if (tile->creatures.size() == 0)
					continue;
				for (cit = tile->creatures.begin(); cit != tile->creatures.end(); cit++)
				{
					teleportCreature((*cit), 15+i, 126, 7,true);
					break;
				}
			}
		}
		for (int i = 0; i < 3; i++)
		{
			Tile* tile = getTile(32+i,153,7);
			if (tile) {
				if (tile->creatures.size() == 0)
					continue;
				for (cit = tile->creatures.begin(); cit != tile->creatures.end(); cit++)
				{
					teleportCreature((*cit), 15+i, 127, 7,true);
					break;
				}
			}
		}
		tile = getTile(33,151,7);
		if (tile) {
			if (tile->creatures.size() != 0)
			{
				for (cit = tile->creatures.begin(); cit != tile->creatures.end(); cit++)
				{
					teleportCreature((*cit), 16, 125, 7,true);
					break;
				}
			}
		}
	}
	else if (id == 9)
	{
		ItemVector::iterator iit;
		Tile* t = getTile(16, 124, 7);
		for (iit = t->downItems.begin(); iit != t->downItems.end(); iit++)
		{
			if ((*iit)->getID() == 1232)
			{
				Item* item = (*iit);
				t->removeThing(item);
				delete item;
				break;
			}
		}
		t = getTile(20, 118, 7);
		for (iit = t->downItems.begin(); iit != t->downItems.end(); iit++)
		{
			if ((*iit)->getID() == 1232)
			{
				Item* item = (*iit);
				t->removeThing(item);
				delete item;
				break;
			}
		}
		t = getTile(21, 118, 7);
		for (iit = t->downItems.begin(); iit != t->downItems.end(); iit++)
		{
			if ((*iit)->getID() == 1232)
			{
				Item* item = (*iit);
				t->removeThing(item);
				delete item;
				break;
			}
		}
		creatureBroadcastTileUpdated(Position(16,124,7));
		creatureBroadcastTileUpdated(Position(20,118,7));
		creatureBroadcastTileUpdated(Position(21,118,7));
	}

	OTSYS_THREAD_UNLOCK(mapLock)
}

void Map::savePlayer(Player* player)
{
	if (player->accountNumber == g_config.getGlobalNumber("guestaccount", 111111))
		return;
	std::string playerName = player->getName();
	player->savePlayer(playerName);
	AccData accData;
	//accData.level = player->level;
	//accData.maglevel = player->maglevel;
	accData.lookbody = player->lookbody;
	accData.lookfeet = player->lookfeet;
	accData.lookhead = player->lookhead;
	accData.looklegs = player->looklegs;
	accData.lookmaster = player->lookmaster;
	accData.lookmaster = player->looktype;
	//memcpy(accData.skills, player->skills, sizeof(player->skills));
	//accData.healthmax = player->healthmax;
	//accData.manamax = player->manamax;
	accData.experience = player->experience;
	SavedAccs[player->accountNumber] = accData;
}

void Map::loadPlayer(Player* player)
{
	if (player->accountNumber == g_config.getGlobalNumber("guestaccount", 111111))
		return;
	std::map<int, AccData>::iterator sit = SavedAccs.find(player->accountNumber);
	if (sit != SavedAccs.end())
	{
		AccData myacc = (*sit).second;
		//player->level = myacc.level;
		//player->maglevel = myacc.maglevel;
		player->lookbody = myacc.lookbody;
		player->lookfeet = myacc.lookfeet;
		player->lookhead = myacc.lookhead;
		player->looklegs = myacc.looklegs;
		player->lookmaster = myacc.lookmaster;
		player->looktype = myacc.lookmaster;
		//memcpy(player->skills, myacc.skills, sizeof(myacc.skills));
		//player->healthmax = myacc.healthmax;
		//player->manamax = myacc.manamax;
		player->experience = myacc.experience;
		updateLevel(player, getLevel(player->experience), false);
		//player->setNormalSpeed();
	}
}

void Map::unloadPlayer(Player* player)
{
	if (player->accountNumber == g_config.getGlobalNumber("guestaccount", 111111))
		return;
	std::map<int,AccData>::iterator pit = SavedAccs.find(player->accountNumber);
	if (pit != SavedAccs.end())
		SavedAccs.erase(pit);
}

void Map::playerLogin(Player* player)
{

	if (player->accountNumber == g_config.getGlobalNumber("guestaccount", 111111))
		return;
	
	OTSYS_THREAD_LOCK(mapLock)
	std::map<long, Creature*>::iterator i;
	for( i = playersOnline.begin(); i != playersOnline.end(); i++ )
	{
		Player* p = dynamic_cast<Player*>(i->second);
		if (p)
			p->sendVIP(player, 1);
	}

	OTSYS_THREAD_UNLOCK(mapLock)
}

void Map::playerLogout(Player* player)
{
	if (player->accountNumber == g_config.getGlobalNumber("guestaccount", 111111))
		return;

	OTSYS_THREAD_LOCK(mapLock)
	std::map<long, Creature*>::iterator i;
	for( i = playersOnline.begin(); i != playersOnline.end(); i++ )
	{
		Player* p = dynamic_cast<Player*>(i->second);
		if (p)
			p->sendVIP(player, 0);
	}

	OTSYS_THREAD_UNLOCK(mapLock)
}

Creature* Map::getNewRandomTarget(Creature* creature, char voc)
{
	//OTSYS_THREAD_LOCK(mapLock)
		
	std::vector<Creature*> list;
	std::vector<Player*> newlist, newlist2;
	getSpectators(Range(creature->pos), list);
	for(int i = 0; i < list.size(); i++)
	{
		Player* p = dynamic_cast<Player*>(list[i]);
		if(p && p->access == 0)
		{
			Tile* t = getTile(p->pos.x, p->pos.y, p->pos.z);
			if (t && !t->isPz())
			{
				newlist.push_back(p);
				if (p->voc != voc)
					newlist2.push_back(p);
			}
		}
	}

	int listsize = newlist2.size();
	if (listsize)
	{
		int i = random_range(0, listsize-1);
		//OTSYS_THREAD_UNLOCK(mapLock)
		return newlist2[i];
	}
	else if (listsize = newlist.size())
	{
		int i = random_range(0, listsize-1);
		//OTSYS_THREAD_UNLOCK(mapLock)
		return newlist[i];
	}
	else
	{
		//OTSYS_THREAD_UNLOCK(mapLock)
		return NULL;
	}
}
