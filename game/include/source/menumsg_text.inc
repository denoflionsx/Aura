// Menu labels, help and warnings; an embedded \0 splits lines

const char* personalMenuHelp[10] = {
    "Select a skill that can be used.\0\0\0",
    "Select item in possession.\0\0\0",
    "Select key item in possession.\0\0",
    "Discard item in possession.\0\0\0",
    "Check character status.\0\0\0",
    "Change equipment.\0\0\0",
    "Form a party with players who have\0given their member addresses.\0\0",
    "Return to the town from the field.\0\0\0",
    "Log Out and return to The World\0Log In Screen.\0\0",
    "Information on current area.\0\0\0",
};

const char* optionMenuHelp[8] = {
    "Change controller settings.\0\0\0",       "Switch vibration function ON/OFF.\0\0\0",
    "Adjust the screen position.\0\0\0",       "Change sound settings.\0\0\0",
    "Switch Data Drain demo ON/OFF.\0\0\0",    "Switch voiceover language.\0\0\0",
    "Switch dialog box in movies ON/OFF.\0\0", "Quit the game and return to\0Title Screen.\0\0",
};

const char* resetMenuInfo[2] = {
    "#YQuit#W and return to #YTitle Screen#W.\0\0\0",
    "#YData not saved will be lost.#W\0Proceed?\0\0",
};

const char* vibrationMenuInfo[2] = {
    "Vibration is turned #YON#W.\0\0\0",
    "Vibration is turned #YOFF#W.\0\0\0",
};

const char* datadrainDemoMenuInfo[2] = {
    "Demo will run during Data Drain.\0\0\0",
    "Demo will not run during Data Drain.\0\0",
};

const char* ctrlMenuHelp[4] = {
    "Current settings: #YA-1#W.\0\0\0",
    "Current settings: #YA-2#W.\0Camera rotation is opposite A-1.\0",
    "Current settings: #YB-1#W.\0\0\0",
    "Current settings: #YB-2#W.\0Camera rotation is opposite B-1.\0",
};

const char* voiceMenuInfo[2] = {
    "Voiceover is set to #YEnglish#W.\0\0\0",
    "Voiceover is set to #YJapanese#W.\0\0\0",
};

const char* strwinMenuInfo[2] = {
    "Dialog box is turned #YON#W.\0\0\0",
    "Dialog box is turned #YOFF#W.\0\0\0",
};

const char* ctrlMenuStr = "A-1             A-2             B-1             B-2             ";

const char* soundMenuStr = "Main Volume     BGM Volume      SE Volume       Output          Mono            Stereo          ";

const char* ctrlMenuStrBtn = "Personal Menu   Chat Menu       Action/Execute  Cancel          Options         Map Mode        ";

const char* ctrlMenuStrCam = "Zoom In         Zoom Out        Rotate          Change View     Reset           ";

const char* ctrlMenuStrMov = "Move Player     Select Menu     ";

const char* dialogDefault = "OK              Cancel          ";

const char* dialogOnOff = "ON              OFF             ";

const char* dialogVoice = "English         Japanese        ";

const char* chatMenuStr =
    "Skills!\0First Aid!\0Weaken!\0Strengthen!\0Don't use skills!\0Attack!\0Magic!\0Use Sprite Ocarina!\0Operation Wonder Battle\0Operation Union Battle\0Operation Follow Me\0Operation Recover\0Designate Target\0Designate Skill\0Assemble\0Standby\0Everyone gather!\0Let's scatter!\0Change Equipment\0";

const char* chatMenuTag = "Skill Usage     \0Strategy        \0Members         \0";

const char* chatMenuHelp[19] = {
    "Use both physical and magical\0attack skills in this battle.\0(If no skills, use items instead.)\0",
    "Use recovery skills.\0(If no skills, use items instead.)\0\0",
    "Use weakening skills on enemies.\0(If no skills, use items instead.)\0\0",
    "Use strengthening skills on\0allies.\0(If no skills, use items instead.)\0",
    "Do not use skills or items.\0\0\0",
    "Use physical attack skills in this\0battle.\0\0",
    "Use magical attack skills in this\0battle.\0(If no skills, use items instead.)\0",
    "Use Sprite Ocarina.\0\0\0",
    "Attack the closest enemy. \0Do not use skills or items.\0\0",
    "Everyone attack the same enemy.\0Do not use skills or items.\0\0",
    "Assemble and move in formation.\0If enemies close by, attack.\0Do not use skills or items.\0",
    "Do not move and recover yourself.\0\0\0",
    "Choose target to attack\0\0",
    "Choose skill to be used.\0\0\0",
    "Assemble everyone.\0\0\0",
    "Allies will be on their own.\0\0\0",
    "Select member you want to command.\0\0\0",
    "Change equipment of selected\0party member.\0\0",
    "Use recovery skills.\0(If no skills, use items instead.)\0\0",
};

const char* chatMenuWarn[3] = {
    "There is no skill you can use.\0\0\0",
    "Equipment cannot be changed\0while performing skills.\0\0",
    "Cannot change equipment.\0\0\0",
};

const char* chatActionStr[1] = {
    ", \0attack \0yourself!\0 on \0use \0Everyone, \0\0come here!\0standby!\0first Aid!\0!\0",
};

const char* skillMenuTag = "Attack          \0Magic           \0Recovery        \0Strengthen      \0Weaken          \0Data Drain      \0";

const char* skillMenuHelp[4] = {
    "You cannot use Skills in towns.\0\0\0",
    "Not enough SP.\0\0\0",
    "I promised.\0I can't use it.\0\0",
    "Cannot use Data Drain.\0\0\0",
};

const char* itemMenuTag = "Items           \0Scrolls         \0Books           \0Treasure        \0Equipment       \0Key Items       \0";

const char* impItemMenuTag = "Event Item      \0Grunty Food     \0Virus Core      \0Book of 1000    \0";

const char* itemMenuHelp[10] = {
    "You cannot use this item.\0\0\0",
    "You cannot use this item in towns.\0\0\0",
    "You can only use this item in\0fields.\0\0",
    "You can only use this item in\0dungeons.\0\0",
    "You cannot use this item here.\0\0\0",
    "You cannot use it during battle.\0\0\0",
    "How many do you wish to discard?\0\0\0",
    "Discard \0\0\0",
    "You can only use this item\0in towns.\0\0",
    "Return to the field.\0\0\0",
};

const char* targetMenuInfo = "Select target you wish to use \0.\0\0";

const char* targetMenuWarn = "No target in range.\0\0\0";

const char* targetMenuDrainWarn = "Cannot Data Drain!\0Must #YPROTECT BREAK#W the enemy!\0\0";

const char* dataDrainWarn =
    "#YViral infection#W has spread!\0#YData Drain out of control!#W\0Everyone's #YHP and SP has recovered#W!\0#YPhysical Attack#W is down!\0#YPhysical Defense#W is down!\0#YPhysical Accuracy#W is down!\0#YMagical Attack#W is down!\0#YMagical Defense#W is down!\0#YMagical Accuracy#W is down!\0#YDuk Lei#W is cast!\0#YSuvi Lei#W is cast!\0#YDek Do#W is cast!\0#YMiu Lei#W is cast!\0#YRanki Lei#W is cast!\0#YMumyn Lei#W is cast!\0#YMaj Lei#W is cast!\0#YDuk Lei#W is cast on all!\0#YSuvi Lei#W is cast on all!\0#YDek Do#W is cast on all!\0#YMiu Lei#W is cast on all!\0#YRanki Lei#W is cast on all!\0#YMumyn Lei#W is cast on all!\0#YMaj Lei#W is cast on all!\0#YHP is drained#W from all!\0#YSP is drained#W from all!\0#Y200 EXP#W is lost!\0#Y400 EXP#W is lost!\0#Y600 EXP#W is lost!\0#Y800 EXP#W is lost!\0#Y1000 EXP#W is lost!\0Everyone's #YHP and SP is 1#W!\0 disappeared!\0#RSYSTEM ERROR#W\0But nothing happened.\0";

const char* dataDrainEvolutionStr[11][4] = {
    { "!!!!!\0The bracelet is shining...!!!\0\0",
      "Bracelet enhanced by Book of 1000!\0\0\0",
      "#GRyu Book I#W is generated\0by the bracelet.\0\0",
      "#GRyu Book I#W is added to the\0#YKey Items#W list.\0\0" },
    { "!!!!!\0The bracelet is shining...!!!\0\0",
      "Bracelet enhanced by Book of 1000!\0\0\0",
      "#GRyu Book II#W is generated\0by the bracelet.\0\0",
      "#GRyu Book II#W is added to the\0#YKey Items#W list.\0\0" },
    { "!!!!!\0The bracelet is shining...!!!\0\0",
      "Bracelet enhanced by Book of 1000!\0\0\0",
      "#GRyu Book III#W is generated\0by the bracelet.\0\0",
      "#GRyu Book III#W is added to the\0#YKey Items#W list.\0\0" },
    { "!!!!!\0The bracelet is shining...!!!\0\0",
      "Bracelet enhanced by Book of 1000!\0\0\0",
      "#GRyu Book IV#W is generated\0by the bracelet.\0\0",
      "#GRyu Book IV#W is added to the\0#YKey Items#W list.\0\0" },
    { "!!!!!\0The bracelet is shining...!!!\0\0",
      "Bracelet enhanced by Book of 1000!\0\0\0",
      "#GRyu Book V#W is generated\0by the bracelet.\0\0",
      "#GRyu Book V#W is added to the\0#YKey Items#W list.\0\0" },
    { "!!!!!\0The bracelet is shining...!!!\0\0",
      "Bracelet enhanced by Book of 1000!\0\0\0",
      "#GRyu Book VI#W is generated\0by the bracelet.\0\0",
      "#GRyu Book VI#W is added to the\0#YKey Items#W list.\0\0" },
    { "!!!!!\0The bracelet is shining...!!!\0\0",
      "Bracelet enhanced by Book of 1000!\0\0\0",
      "#GRyu Book VII#W is generated\0by the bracelet.\0\0",
      "#GRyu Book VII#W is added to the\0#YKey Items#W list.\0\0" },
    { "!!!!!\0The bracelet is shining...!!!\0\0",
      "Bracelet enhanced by Book of 1000!\0\0\0",
      "#GRyu Book VIII#W is generated\0by the bracelet.\0\0",
      "#GRyu Book VIII#W is added to the\0#YKey Items#W list.\0\0" },
    { "!!!!!\0The bracelet is shining...!!!\0\0",
      "Bracelet enhanced by Book of 1000!\0\0\0",
      "You may now use #YDrain Arc#W.\0\0\0",
      "Use it by selecting from\0#YData Drain#W in the Skill Menu.\0\0" },
    { "!!!!!\0The bracelet is shining...!!!\0\0",
      "New enhancement by Book of 1000!\0\0\0",
      "You may now use #Y2128 Drain#W.\0\0\0",
      "Use it by selecting from\0#YData Drain#W in the Skill Menu.\0\0" },
    { "!!!!!\0The bracelet is shining...!!!\0\0",
      "Final enhancement by Book of 1000!\0\0\0",
      "You may now use #YDrain Heart#W.\0\0\0",
      "Use it by selecting from\0#YData Drain#W in the Skill Menu.\0\0" },
};

const char* statusBeffStr[5] = {
    "Added Effect During Battle\0Possible chance of draining the\0opponent's HP.\0Life Drain\0",
    "Added Effect During Battle\0Possible chance of draining the\0opponent's SP.\0Skill Drain\0",
    "Added Effect During Battle\0Possible chance of inflicting double\0damage.\0Critical Hit\0",
    "Added Effect During Battle\0Possible chance of placing opponent\0near death.\0Death\0",
    "Added Effect During Battle\0Possible chance of receiving\0no damage from enemy attacks.\0No Damage\0",
};

const char* statusMenuStr[6] = {
    "Level           EXP             Money           Class           ",
    "Physical:       Magical:        Attack          Defense         Accuracy        Evade           Others:         ",
    "Skills:         ",
    "Added Effects:  ",
    "Equipment:      ",
    "Items           ",
};

const char* statusClassStr = "Twin Blade\0Blademaster\0Heavy Blade\0Heavy Axeman\0Long Arm\0Wavemaster\0";

const char* statusMenuHelp[5][15] = {
    { "Equipped Weapon\0\x81\xA2 button: view status of weapon.\0",
      "Equipped Head Armor\0\x81\xA2 button: view status of armor.\0",
      "Equipped Body Armor\0\x81\xA2 button: view status of armor.\0",
      "Equipped Hand Armor\0\x81\xA2 button: view status of armor.\0",
      "Equipped Leg Armor\0\x81\xA2 button: view status of armor.\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "Attack power.\0\0",
      "Defend against opponent's\0attacks.\0",
      "Attack accuracy.\0\0",
      "Evade opponent's attacks.\0\0" },
    { "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "Magic power.\0\0",
      "Defense against opponent's\0magics.\0",
      "Magic accuracy.\0\0",
      "Evade opponent's magics.\0\0" },
    { "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "Affects Earth Element\0attack and defense.\0",
      "Affects Water Element\0attack and defense.\0",
      "Affects Fire Element\0attack and defense.\0",
      "Affects Wood Element\0attack and defense.\0" },
    { "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "Affects Thunder Element\0attack and defense.\0",
      "Affects Darkness Element\0attack and defense.\0",
      "Prevents curse, sleep, charm,\0confusion, and magic down.\0",
      "Prevents poison, paralysis, slow,\0physical, and element down.\0" },
    { "\x81\xA2 button: view status.\0\0",
      "\x81~ button: change equipment.\0\x81\xA2 button: view status.\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "\0\0",
      "Attack power.\0\0",
      "Defend against opponent's\0attacks.\0",
      "Attack accuracy.\0\0",
      "Evasion against opponent's\0attacks.\0" },
};

const char* equipChangeStr[5] = {
    "Equipped        Weapon:         Available       Weapon:         ", "Equipped        Head Armor:     Available       Head Armor:     ",
    "Equipped        Body Armor:     Available       Body Armor:     ", "Equipped        Hand Armor:     Available       Hand Armor:     ",
    "Equipped        Leg Armor:      Available       Leg Armor:      ",
};

const char* equipMenuWarn[2] = {
    "Cannot hold more than 40 different\0items.\0Unable to change equipment.\0",
    "Cannot hold more than 99 of this\0item.\0Unable to change equipment.\0",
};

const char* partyMenuHelp[3] = {
    "Add players with member address\0to your party.\0\0",
    "Remove member from party.\0\0\0",
    "Disband party and part with\0all members.\0\0",
};

const char* partyMenuWarn[5] = {
    "You can only form parties in towns.\0\0",
    "You cannot use this command\0unless in a party.\0\0",
    "Only 3 members to a party.\0Please remove current member by\0choosing \"Remove\" or \"Disband.\"\0",
    "There are no members to join\0your party.\0\0",
    "There is no response to the\0Flash Mail.\0Player is absent from The World.\0",
};

const char* partyInMenuInfo[2] = {
    "Add \0 to your party.\0\0",
    "Calling party member.\0Please stand by.\0\0",
};

const char* partyOutMenuInfo[2] = {
    "Remove \0 from your party.\0\0",
    "Removing all members.\0\0",
};

const char* gateoutMenuInfo = "Return to town.\0\0\0";

const char* logoutMenuInfo = "Log Out and return to Log In Screen.\0\0\0";

const char* inBattleMenuWarn = "Cannot use during battle.\0\0\0";

const char* getItemMenuStr =
    "You now have \0You already have 99 \0You can only have 40 different items.\0Exchange with a current item?\0Gave up \0Discarded \0's member address!\0#W is added to the Word List.\0It is added to #YKey Items#W.\0and now have \0Give up \0Discard \0#W for \0";

const char* getTrapMenuStr = "Set off trap!\0Critical damage from #YExplosion#W!\0#YPoison Gas#W blow!\0#YCursed Gas#W blow!\0But nothing happened.\0";

const char* getSkillMenuStr = "Received effects of #Y";

const char* timeIdolMenuHelp[4] = {
    "#YOutside the Ranking#W\0\0\0",
    "#YRanked In#W\0\0\0",
    "Renewed \0 #Wrecord.\0Received rank of \0",
    "Current time: #R\0\0\0",
};

const char* timeIdolMenuStr =
    "#YFirst Place\0#YSecond Place\0#YThird Place\0#YFourth Place\0#YFifth Place\0#YMaster Supreme#W.\0#YHyper Falcon#W.\0#YSonic Hawk#W.\0#YMach Wolf#W.\0#YFurious Tiger#W.\0";

const char* timeIdolRankDefStr[10] = {
    "Balmung", "00:02:12", "Orca", "00:02:26", "Sieg", "00:02:54", "Highlander", "00:03:38", "NOG", "00:04:45",
};

const char* fountainMenuHelp[29] = {
    "This spring has a strange feel.\0Maybe I should throw in a\0weapon or a piece of armor.\0",
    "You have nothing to throw in.\0\0\0",
    "Throw in #G\0\0\0",
    " #Wwas thrown in.\0\0\0",
    "Did you lose a Golden Axe?\0Or was it a Silver Axe?\0\0",
    "A Golden Axe you say?\0\0\0",
    "A Silver Axe you say?\0\0\0",
    "What?! Neither one?\0\0\0",
    "Hmmm...\0\0\0",
    "Let's see... then is it this?\0\0\0",
    "Just between us...\0\0\0",
    "With a weapon of this level,\0there's nothing I can do.\0\0",
    "Go to a level much more difficult\0and ask Grandpa.\0\0",
    "In consolation, take this...\0\0\0",
    "Till next time.\0Goodbye...\0\0",
    "Was it a Golden Axe you dropped?\0Or was it a Silver Axe?\0\0",
    "A Golden Axe you say?\0\0\0",
    "A Silver Axe you say?\0\0\0",
    "What?! Neither one?\0\0\0",
    "Hmmm...\0\0\0",
    "Let's see... then is it this?\0\0\0",
    "Just between us...\0\0\0",
    "With a weapon of this level,\0there's nothing I can do.\0\0",
    "You'll have to go to a spring\0in a stronger server.\0\0",
    "In consolation, take this...\0\0\0",
    "See you later, alligator...\0\0\0",
    "All right! This item is way better\0than before.\0",
    "Looks like it changed into\0something better.\0\0",
    "Hmm... did this item get\0weaker?\0\0",
};

const char* fountainMenuStr = "Neither         Golden Axe      Silver Axe      ";

const char* fountainNameStr =
    "Monsieur Lv. 1\0Monsieur Lv. 2\0Monsieur Lv. 3\0Monsieur Lv. 4\0Monsieur Lv. 5\0Grandpa Lv. 1\0Grandpa Lv. 2\0Grandpa Lv. 3\0Grandpa Lv. 4\0Grandpa Lv. 5\0";

const char* breederMenuStr = "About Grunties  \0About Food      \0About Breeding  \0Flag Race       \0Rankings        \0";

const char* breedingMenuStr = "Size            Body Odor       Rebel           Brutality       Intelligence    Purity          ";

const char* breedingMenuHelp[2] = {
    "There is no food.\0\0",
    "Give \0\0",
};

const char* tradeMenuStr = "%9%A%9%A%9%A%9%A        Approve         ";

const char* tradeMenuHelp[7] = {
    "Please select an item from the \0item list presented by the trader.\0\0",
    "Select item(s) to trade with.\0You can trade if the word \0\"Approve\" lights up.\0",
    "Trade under these conditions?\0\0\0",
    "There are no items to trade.\0\0\0",
    "You cannot trade because you \0will exceed item type limit of 40.\0\0",
    "You cannot trade because you \0will exceed the limit of 99 \0items of the same type.\0",
    "Sorry, I'm all out of items.\0\0\0",
};

const char* presentMenuHelp[6] = {
    "Select number to give.\0\0\0", "Give \0\0\0", "No items you can give.\0\0", " received \0\0\0", " equipped \0\0\0", " used \0\0",
};

const char* shopStr = "Money           Possess         Store           Withdraw        In Storage      Give            Discard         ";

const char* sellMenuHelp[2] = {
    "How many will you sell?\0\0\0",
    "Selling \0 #Wat \0GP.\0",
};

const char* buyMenuHelp[5] = {
    "How many will you buy?\0\0\0",
    "Buying \0 #Wat \0GP.\0",
    "Not enough money.\0\0\0",
    "You cannot buy because you \0will exceed the item type limit\0of 40.\0",
    "You cannot buy because you \0will exceed the limit of 99 \0items of the same type.\0",
};

const char* itemDepositMenuHelp[4] = {
    "How many will you store?\0\0\0",
    "Storing \0\0\0",
    "You can only store 99 different\0item types.\0\0",
    "You have already stored 99 of\0this item.\0\0",
};

const char* itemDrawMenuHelp[4] = {
    "How many are you withdrawing?\0\0\0",
    "Withdrawing \0\0\0",
    "You cannot withdraw because you \0will exceed the item type limit\0of 40.\0",
    "You cannot withdraw because you \0will exceed the limit of 99 \0items of the same type.\0",
};

const char* recordMenuStr = "slot 1          slot 2          Unused          Data            MEMORY CARD     ";

const char* clearFlagStr[4] = {
    "You now have the Data Flag for\0.hack//INFECTION.\0Save?\0",
    "You now have the Data Flag for\0.hack//MUTATION.\0Save?\0",
    "You now have the Data Flag for\0.hack//OUTBREAK.\0Save?\0",
    "You now have the Data Flag for\0.hack//QUARANTINE.\0Save?\0",
};

const char* gateMenuHelp[5] = {
    "Randomly combine to form keyword.\0\0\0", "Enter keyword by hand.\0\0\0",
    "Lists of words from events.\0\0\0",       "History of keywords entered at\0random or by hand.\0\0",
    "Move to different town (server).\0\0\0",
};

const char* gtNewInfo[3] = {
    "Select word for Part A.\0\0",
    "Select word for Part B.\0\0",
    "Select word for Part C.\0\0",
};

const char* gtHackInfo = "#RPROTECTED#W\0You cannot warp to this area.\0\0";

const char* gtMenuInfo = "Warp to";

const char* gtNewStr0 =
    "Warp            \0Cancel          \0Battle Level:   \0Element:        \0Earth           \0Water           \0Fire            \0Wood            \0Thunder         \0Darkness        \0";

const char* gtNewStr1[12] = {
    "Field Type", "Dungeon", "Weather", "Ground Level", "Structures", "Area Level", "Monsters", "Items", "Magic Portals", "Part A", "Part B", "Part C",
};

const char* gtTownMenuStr = " \x83\xA2 Server\0 \x83\xA6 Server\0 \x83\xA9 Server\0 \x83\xB0 Server\0 \x83\xB6 Server\0";

const char* gtTownMenuHelp[5] = {
    "Warp to \x83\xA2 Server's root town,\0Aqua Capital Mac Anu.\0\0",
    "Warp to \x83\xA6 Server's root town,\0Highland City Dun Loireag.\0\0",
    "Warp to \x83\xA9 Server's root town,\0Cultural City Carmina Gadelica.\0\0",
    "Warp to \x83\xB0 Server's root town,\0Aerial City Fort Ouph.\0\0",
    "Warp to \x83\xB6 Server's root town,\0Relic City Lia Fail.\0\0",
};

const char* serverStr = "\x83\xA2\0\x83\xA6\0\x83\xA9\0\x83\xB0\0\x83\xB6\0";

const char* gtHackStr = "Rotate          Add/Subtract    Execute         Cancel          ";

const char* gtTownMenuWarn = "No servers have been registered.\0\0";

const char* gtListMenuWarn = "No area codes are registered.\0\0";

const char* deadInfo = "Cannot be used while dead.\0\0";

const char* showMapInfo = "Fairies are investigating the map.\0\0";

const char* statusUpStr =
    "increased by \0decreased by \0Physical Attack \0Physical Defense \0Physical Accuracy \0Physical Evasion \0Magical Attack \0Magical Defense \0Magical Accuracy \0Magical Evasion \0Earth Element \0Water Element \0Fire Element \0Wood Element \0Thunder Element \0Darkness Element \0HP \0SP \0";

const char* trapDischargeStr = "Disarmed trap.\0\0";

const char* puccigusoCallWarnStr = "There are no Grunties you can\0call in this server.\0\0";

const char* puccigusoSelectStr = "Please select the Grunty you would\0like to call.\0\0";

const char* installWarnStr = "#RINSTALLATION ERROR#W\0Character data overwrite is\0forbidden.\0";

const char* tpcTalkStr = "I'll trade \0 #Wfor \0\0";

const char* helpStr[4] = {
    ": Talk",
    ": Attack",
    ": Investigate",
    ": Destroy",
};

const char* cheatHpStr = "01*#4>67%:";

const char* newMailStr = "You have new mail.";

const char* kyviaStatusStr = "Physical Tol.\0Magic Tol.\0Earth Tol.\0Water Tol.\0Fire Tol.\0Wood Tol.\0Thunder Tol.\0Darkness Tol.\0Supreme Defense\0";

const char* raceMenuHelp[8] = {
    "It costs 100GP to participate.\0Proceed?\0\0",
    "I await for your returning\0challenge.\0\0",
    "Unfortunately you do not have\0enough money to participate. I\0await for you to challenge again.\0",
    "Select Grunty\0\0",
    "Start the race with this Grunty?\0\0\0",
    "Race Paused\0\0\0",
    "Do you wish to quit?\0\0\0",
    "The current record is\0:\0:\0",
};

const char* dialogContinue = "Continue        Quit            ";

const char* raceMenuStr[4] = {
    "Rankings        1st Place       2nd Place       3rd Place       ",
    ":",
    "Speed           Acceleration    Turning         ",
    "\x81~ \x81\xA2 \x81\x9B %9%A        ",
};

const char* registMenuTag = "Weapons         Armors          Items           Key Items       ";

const char* registMenuHelp[4] = {
    "There are no items you can\0register.\0\0",
    " items were registered to the\0list from your possession.\0\0",
    " items were registered to the\0list from Elf's Haven.\0\0",
    "Number of items registered:\0#Y more items need to be registered\0to complete the list.\0",
};

const char* registMenuSubTag[4] = {
    "Twin Blade      \0Blademaster     \0Heavy Blade     \0Heavy Axeman    \0Long Arm        \0Wavemaster      ",
    "Head            \0Body            \0Hand            \0Leg             \0                \0                ",
    "Items           \0Scrolls         \0Treasure        \0                \0                \0                ",
    "Grunty Food     \0Virus Core      \0                \0                \0                \0                ",
};

const char* gateWordListMsg[133] = {
    "Dummy\0\0\0",
    "Dummy\0\0\0",
    "Dummy\0\0\0",
    "Dummy\0\0\0",
    "Dummy\0\0\0",
    "Dummy\0\0\0",
    "Dummy\0\0\0",
    "Dummy\0\0\0",
    "Dummy\0\0\0",
    "Dummy\0\0\0",
    "Dummy\0\0\0",
    "Dummy\0\0\0",
    "Dummy\0\0\0",
    "Use this keyword to warp directly\0to Net Slum.\0\0\0",
    "Area revealed by Orca.\0For beginners.\0\0",
    "Area revealed by BlackRose.\0Very suspicious...\0\0",
    "Area written in e-mail from\0ROY@BANDAI. Unlock the mystery\0behind the Aerial Fleet!\0",
    "Area posted on the Board where\0the girl like figure was\0witnessed.\0",
    "Area from Mia's mail.\0Told to come alone.\0\0",
    "Area known as the \"Protected Area\"\0according to a post on the Board.\0\0",
    "Area posted on the Board where\0the girl like figure was\0witnessed.\0",
    "Area invited to by Elk.\0\0\0",
    "Area revealed by Mistral.\0Rumored to be dangerous.\0\0",
    "Area revealed from BlackRose's\0investigation.\0\0",
    "Area revealed by Bob.\0\0\0",
    "Area revealed by Linda.\0\0\0",
    "Area designated to meet up with\0friend of Alf, who is missing;\0and contacted by BlackRose.\0",
    "Area where Meg's friend is\0missing. It was erased from the\0Board, but Helba e-mailed you.\0",
    "Area challenged by the Golden\0Goblin to play tag.\0First Round\0",
    "Area for beginners written on\0the Board.\0\0",
    "Area where you are asked to\0bear witness by Piros when\0he defeats the monster.\0",
    "Area where recovery item to\0heal Piros is hidden.\0\0",
    "According to the Board, \0Kotetsu Sword is located here.\0\0",
    "Keyword in Gardenia's Fan Club\0post.\0\0",
    "Area invited to by Gardenia.\0\0\0",
    "According to the Board,\0Spiral Edge is located here.\0\0",
    "There might be a hidden item.\0\0\0",
    "There might be a hidden item.\0\0\0",
    "There might be a hidden item.\0\0\0",
    "Area challenged by the Golden\0Goblin to play tag.\0Second Round\0",
    "Area challenged by the Golden\0Goblin to play tag.\0Third Round\0",
    "Area challenged by the Golden\0Goblin to play tag.\0Fourth Round\0",
    "Area challenged by the Golden\0Goblin to play tag.\0Fifth Round\0",
    "Keyword in an anonymous e-mail.\0Might get information about \0comatose players...\0",
    "Area posted on the Board where\0the girl like figure was\0witnessed.\0",
    "New protected area posted on\0the Board.\0\0",
    "Area to investigate, as requested\0by Lios. Data pollution is\0advancing.\0",
    "Area written in Aura's e-mail.\0Is this where she is?\0\0",
    "Area written in e-mail from Linda.\0Balmung headed there while\0investigating Orca's tracks.\0",
    "According to 01,  Wiseman, who has\0knowledge about the Epitaph of\0Twilight is in this area.\0",
    "Area where Spark Sword is hidden.\0Trade it with Wiseman for info on\0Epitaph of Twilight.\0",
    "Area posted on the Board where\0a mysterious figure was witnessed.\0\0",
    "Area revealed by wandering AI\0Plaird.\0Net Slum seems to be here...\0",
    "Area challenged by the Golden\0Goblin to play tag.\0Sixth Round\0",
    "Area challenged by the Golden\0Goblin to play tag.\0Seventh Round\0",
    "Area challenged by the Golden\0Goblin to play tag.\0Eighth Round\0",
    "Area challenged by the Golden\0Goblin to play tag.\0Ninth Round\0",
    "Area challenged by the Golden\0Goblin to play tag.\0Tenth Round\0",
    "Area in the Board's thread.\0Nuke Usagimaru Show will be shown.\0\0",
    "Area where Marlo instructed\0#0 to come alone.\0\0",
    "According to the Board thread,\0Trading Convention will be held\0at B1 floor of the dungeon.\0",
    "Area written in Piros' e-mail.\0The cat that made him suffer\0is here.\0",
    "Area invited to by Gardenia.\0\0\0",
    "Area invited to by Sanjuro.\0Good swords are located here.\0\0",
    "According to the Board, Level 10\0Vine is located here...\0Seems like a hoax though...\0",
    "Area invited to by Moonstone.\0\0\0",
    "Area written in e-mail from\0RIKA@BANDAI. Unlock the mystery\0behind the Aerial City!\0",
    "Dummy\0\0\0",
    "There might be a hidden item.\0\0\0",
    "There might be a hidden item.\0\0\0",
    "There might be a hidden item.\0\0\0",
    "According to the Board, an area\0where Orca was investigating.\0\0",
    "Area designated by Helba.\0To meet her you must go alone.\0\0",
    "According to Helba's research,\0this area's capacity is expanding.\0Possibly one of the 8 Phases.\0",
    "Area requested by Lios to\0investigate.\0Data pollution is advancing.\0",
    "Must get the Virus Core without\0Data Drain in order to get help\0from Lios.\0",
    "Known as the Cursed Area from\0a post on the Board.\0\0",
    "Area posted on the Board where\0a mysterious room was witnessed.\0\0",
    "Area challenged by the Golden\0Goblin to play tag.\0Eleventh Round\0",
    "Area challenged by the Golden\0Goblin to play tag.\0Twelfth Round\0",
    "Area challenged by the Golden\0Goblin to play tag.\0Thirteenth Round\0",
    "Area challenged by the Golden\0Goblin to play tag.\0Fourteenth Round\0",
    "Area challenged by the Golden\0Goblin to play tag.\0Fifteenth Round\0",
    "Area invited to by Nuke Usagimaru.\0\0\0",
    "Keyword from a post on the Board.\0Necrotic Eye that Marlo is looking\0for seems to be here.\0",
    "Area in Rachel's item delivery\0mail. The client is waiting in\0the dungeon.\0",
    "Area revealed by Piros.\0Rare item is found if you cast\0a spell in the dungeon...\0",
    "Area invited to by Gardenia.\0\0\0",
    "Area invited to by Sanjuro.\0Master Sword Quiz Dungeon is\0located there.\0",
    "Area invited to by Moonstone.\0Moon Knife is hidden here.\0\0",
    "Keyword in a post on the Board.\0Terajima Ryoko is waiting for\0help.\0",
    "Area written in e-mail from\0MIN@BANDAI. Unlock the mystery\0of the Floating Creature!\0",
    "There might be a hidden item.\0\0\0",
    "There might be a hidden item.\0\0\0",
    "There might be a hidden item.\0\0\0",
    "There might be a hidden item.\0\0\0",
    "There might be a hidden item.\0\0\0",
    "There might be a hidden item.\0\0\0",
    "There might be a hidden item.\0\0\0",
    "There might be a hidden item.\0\0\0",
    "Area requested by Lios to\0investigate.\0\0",
    "Area revealed by Spiritas, an\0inhabitant of Net Slum.\0There is a mysterious room.\0",
    "According to Wiseman's plan, area\0designated to defeat the Wave\0using the vaccine program.\0",
    "Area revealed by Jinn, an\0inhabitant of Net Slum.\0\0",
    "Area revealed by Sconk, an\0inhabitant of Net Slum.\0\0",
    "Area revealed by Culhwch, an\0inhabitant of Net Slum.\0\0",
    "Area revealed by Dorin, an\0inhabitant of Net Slum.\0\0",
    "According to Helba, a sudden surge\0in data is confirmed in this area.\0\0",
    "Area revealed by Tartarga, an\0inhabitant of Net Slum. Wandering AI\0Harald headed here.\0",
    "Area challenged by the Golden\0Goblin to play tag.\0Sixteenth Round\0",
    "Area challenged by the Golden\0Goblin to play tag.\0Seventeenth Round\0",
    "Area challenged by the Golden\0Goblin to play tag.\0Eighteenth Round\0",
    "Area challenged by the Golden\0Goblin to play tag.\0Nineteenth Round\0",
    "Area challenged by the Golden\0Goblin to play tag.\0Twentieth Round\0",
    "Area invited to by Moonstone.\0\0\0",
    "Area invited to by Marlo.\0\0\0",
    "Area with job request from\0Rachel's Rescue Service.\0\0",
    "Area invited to by Piros to defeat\0an evil player.\0\0",
    "There might be a hidden item.\0\0\0",
    "There might be a hidden item.\0\0\0",
    "Keyword on the Board.\0Bear and Mimiru are meeting here.\0\0",
    "Keyword on the Board.\0A red wand is witnessed here.\0\0",
    "Keyword on the Board.\0A player is calling for Subaru.\0Will she appear?\0",
    "Area invited by Terajima Ryoko.\0There is an interesting item.\0\0",
    "Area invited by both BlackRose\0and Terajima Ryoko. I have a bad\0feeling about this...\0",
    "Keyword from Aura's mail.\0A new life is about to be born in\0this area.\0",
    "Dummy Message\0\0\0",
    "Dummy Message\0\0\0",
    "Dummy Message\0\0\0",
    "Dummy Message\0\0\0",
    "Dummy Message\0\0\0",
    "Dummy Message\0\0\0",
    "Dummy Message\0\0\0",
};

const char* epitaphStr0X[1] = {
    "It is illegible.\0\0\0",
};
