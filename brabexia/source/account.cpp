#include <algorithm>
#include <iostream>
#include <cstring>

#include "definitions.h"

#include <libxml/xmlmemory.h>
#include <libxml/parser.h>

#include "item.h"
#include "account.h"
#include "player.h"

Account::Account()
  : accType(0), premDays(0)
{
}


Account::~Account()
{
}

bool Account::openAccount(const std::string &account, const std::string &givenpassword)
{
  std::string filename = "data/accounts/" + account + ".xml";

  xmlDocPtr doc = xmlParseFile(filename.c_str());

  if (doc)
  {
    xmlNodePtr root, p, tmp;
    root = xmlDocGetRootElement(doc);

    if (!root || xmlStrcmp(root->name,(const xmlChar*) "account"))
    {
      xmlFreeDoc(doc);
      return false;
    }

    p = root->children;

    // perhaps verify name
    xmlChar* passwordProp = xmlGetProp(root, (const xmlChar *)"pass");

    if (!passwordProp || givenpassword != (const char*)passwordProp) {
      if (passwordProp)
        xmlFree(passwordProp);
      xmlFreeDoc(doc);
      return false;
    }

    password = (const char*)passwordProp;
    xmlFree(passwordProp);

    xmlChar* typeProp = xmlGetProp(root, (const xmlChar*)"type");
    if (typeProp) {
      accType = atoi((const char*)typeProp);
      xmlFree(typeProp);
    }
    xmlChar* premDaysProp = xmlGetProp(root, (const xmlChar*)"premDays");
    if (premDaysProp) {
      premDays = atoi((const char*)premDaysProp);
      xmlFree(premDaysProp);
    }


    // now load in characters.
    while (p)
    {
      const char* str = (char*)p->name;

      if (strcmp(str, "characters") == 0)
      {
        tmp = p->children;
        while(tmp)
        {
          xmlChar* temp_a = xmlGetProp(tmp, (const xmlChar*)"name");

          if ((strcmp((const char*)tmp->name, "character") == 0) && temp_a)
            charList.push_back((const char*)temp_a);
          if (temp_a)
            xmlFree(temp_a);

          tmp = tmp->next;
        }
      }
      p = p->next;
    }
    xmlFreeDoc(doc);

    // Organize the char list.
    charList.sort();

    return true;
  }

  return false;
}


bool Account::openPlayer(const std::string &name, const std::string &givenpassword, Player &player)
{
  if (name.empty() || name.find_first_of("/\\") != std::string::npos ||
      name.find("..") != std::string::npos || name.find('\0') != std::string::npos)
    return false;

  std::string filename="data/players/"+name+".xml";

  xmlDocPtr doc;
  doc = xmlParseFile(filename.c_str());

  if (doc)
  {
    xmlNodePtr root, tmp, p, slot;
    root=xmlDocGetRootElement(doc);

    if (!root || xmlStrcmp(root->name,(const xmlChar*) "player"))
    {
      std::cout << "Strange. Player-Savefile was no savefile for " << name << std::endl;
      xmlFreeDoc(doc);
      return false;
    }

    p = root->children;

    xmlChar* accountProp = xmlGetProp(root, (const xmlChar *) "account");
    if (!accountProp)
    {
      xmlFreeDoc(doc);
      return false;
    }

    const std::string account = (const char*)accountProp;
    xmlFree(accountProp);
    if (!openAccount(account, givenpassword) ||
        std::find(charList.begin(), charList.end(), name) == charList.end()) {
      xmlFreeDoc(doc);
      return false;
    }
    player.accountNumber = atoi(account.c_str());
    player.sex=atoi((const char*)xmlGetProp(root, (const xmlChar *) "sex"));
    player.setDirection((Direction)atoi((const char*)xmlGetProp(root, (const xmlChar *) "lookdir")));
    player.experience=atoi((const char*)xmlGetProp(root, (const xmlChar *) "exp"));
    player.level=atoi((const char*)xmlGetProp(root, (const xmlChar *) "level"));
    player.maglevel=atoi((const char*)xmlGetProp(root, (const xmlChar *) "maglevel"));
    player.voc=atoi((const char*)xmlGetProp(root, (const xmlChar *) "voc"));
    player.access=atoi((const char*)xmlGetProp(root, (const xmlChar *) "access"));
    player.setNormalSpeed();
    player.premium = (premDays > 0);

    while (p)
    {
      std::string str=(char*)p->name;
      if(str=="mana")
      {
        player.mana=atoi((const char*)xmlGetProp(p, (const xmlChar *) "now"));
        player.manamax=atoi((const char*)xmlGetProp(p, (const xmlChar *) "max"));
        player.manaspent=atoi((const char*)xmlGetProp(p, (const xmlChar *) "spent"));
      }
      else if(str=="health")
      {
        player.health=atoi((const char*)xmlGetProp(p, (const xmlChar *) "now"));
        player.healthmax=atoi((const char*)xmlGetProp(p, (const xmlChar *) "max"));
        player.food=atoi((const char*)xmlGetProp(p, (const xmlChar *) "food"));
      }
      else if(str=="look")
      {
        player.looktype=atoi((const char*)xmlGetProp(p, (const xmlChar *) "type"));
        player.lookmaster = player.looktype;
        player.lookhead=atoi((const char*)xmlGetProp(p, (const xmlChar *) "head"));
        player.lookbody=atoi((const char*)xmlGetProp(p, (const xmlChar *) "body"));
        player.looklegs=atoi((const char*)xmlGetProp(p, (const xmlChar *) "legs"));
        player.lookfeet=atoi((const char*)xmlGetProp(p, (const xmlChar *) "feet"));
      }
      else if(str=="spawn")
      {
        player.pos.x=atoi((const char*)xmlGetProp(p, (const xmlChar *) "x"));
        player.pos.y=atoi((const char*)xmlGetProp(p, (const xmlChar *) "y"));
        player.pos.z=atoi((const char*)xmlGetProp(p, (const xmlChar *) "z"));
      }
      else if(str=="temple")
      {
        player.masterPos.x=atoi((const char*)xmlGetProp(p, (const xmlChar *) "x"));
        player.masterPos.y=atoi((const char*)xmlGetProp(p, (const xmlChar *) "y"));
        player.masterPos.z=atoi((const char*)xmlGetProp(p, (const xmlChar *) "z"));
      }
      else if(str=="skills")
      {
        tmp=p->children;
        while(tmp)
        {
          if (strcmp((const char*)tmp->name, "skill") == 0)
          {
            xmlChar* skillId = xmlGetProp(tmp, (const xmlChar*)"skillid");
            xmlChar* skillLevel = xmlGetProp(tmp, (const xmlChar*)"level");
            xmlChar* skillTries = xmlGetProp(tmp, (const xmlChar*)"tries");
            if (skillId && skillLevel && skillTries) {
              int id = atoi((const char*)skillId);
              if (id >= 0 && id < 7) {
                player.skills[id][SKILL_LEVEL] = atoi((const char*)skillLevel);
                player.skills[id][SKILL_TRIES] = atoi((const char*)skillTries);
              }
            }
            if (skillId) xmlFree(skillId);
            if (skillLevel) xmlFree(skillLevel);
            if (skillTries) xmlFree(skillTries);
          }
          tmp=tmp->next;
        }
      }
      else if(str=="inventory")
      {
        slot=p->children;
        while (slot)
        {
          if (strcmp((const char*)slot->name, "slot") == 0)
          {
            const xmlChar* slotId = xmlGetProp(slot, (const xmlChar *)"slotid");
            if (!slotId)
            {
              slot = slot->next;
              continue;
            }
            int sl_id = atoi((const char*)slotId);
            xmlFree((void*)slotId);
            if (sl_id < 1 || sl_id > 10)
            {
              slot = slot->next;
              continue;
            }
            if (player.items[sl_id])
            {
              slot = slot->next;
              continue;
            }

            xmlNodePtr itemNode = slot->children;
            while (itemNode && itemNode->type != XML_ELEMENT_NODE)
              itemNode = itemNode->next;
            if (!itemNode || xmlStrcmp(itemNode->name, (const xmlChar*)"item") != 0)
            {
              slot = slot->next;
              continue;
            }

            Item* myitem = new Item();
            if (myitem->unserialize(itemNode) != 0)
            {
              delete myitem;
              slot = slot->next;
              continue;
            }
            player.items[sl_id]=myitem;
          }
          slot=slot->next;
        }
      }
      p=p->next;
    }
    std::cout << "loaded " << filename << std::endl;
    xmlFreeDoc(doc);

    return true;
  }

  return false;
}
