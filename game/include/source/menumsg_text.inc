// Menu labels, help and warnings; an embedded \0 splits lines

char* personalMenuHelp[10] = {
    "Select a skill that can be used.",
    "Select item in possession.",
    "Select key item in possession.\0\0",
    "Discard item in possession.",
    "Check character status.",
    "Change equipment.",
    "Form a party with players who have\0given their member addresses.",
    "Return to the town from the field.",
    "Log Out and return to The World\0Log In Screen.\0\0",
    "Information on current area.",
};

char* optionMenuHelp[8] = {
    "Change controller settings.",
    "Switch vibration function ON/OFF.",
    "Adjust the screen position.",
    "Change sound settings.",
    "Switch Data Drain demo ON/OFF.\0\0",
    "Switch voiceover language.",
    "Switch dialog box in movies ON/OFF.",
    "Quit the game and return to\0Title Screen.",
};

char* resetMenuInfo[2] = {
    "#YQuit#W and return to #YTitle Screen#W.",
    "#YData not saved will be lost.#W\0Proceed?",
};

char* vibrationMenuInfo[2] = {
    "Vibration is turned #YON#W.",
    "Vibration is turned #YOFF#W.",
};

char* datadrainDemoMenuInfo[2] = {
    "Demo will run during data drain.",
    "Demo will not run during data\0drain.",
};

char* ctrlMenuHelp[4] = {
    "Current settings: #YA-1#W.",
    "Current settings: #YA-2#W.\0Camera rotation is opposite A-1.",
    "Current settings: #YB-1#W.",
    "Current settings: #YB-2#W.\0Camera rotation is opposite B-1.",
};

char* voiceMenuInfo[2] = {
    "Voiceover is set to #YEnglish#W.",
    "Voiceover is set to #YJapanese#W.",
};

char* strwinMenuInfo[2] = {
    "Dialog box is turned #YON#W.",
    "Dialog box is turned #YOFF#W.\0\0\0",
};

char* ctrlMenuStr = "A-1             A-2             B-1             B-2             ";

char* soundMenuStr = "Main Volume     BGM Volume      SE Volume       Output          Mono            Stereo          ";

char* ctrlMenuStrBtn = "Personal Menu   Chat Menu       Action/Execute  Cancel          Options         Map Mode        ";

char* ctrlMenuStrCam = "Zoom In         Zoom Out        Rotate          Change View     Reset           ";

char* ctrlMenuStrMov = "Move Player     Select Menu     ";

char* dialogDefault = "OK              Cancel          ";

char* dialogOnOff = "ON              OFF             ";

char* dialogVoice = "English         Japanese        ";

char* chatMenuStr = "Skills!\0First Aid!\0Weaken!\0Strengthen!\0Don't use skills!\0Attack!\0Magic!\0Use Sprite Ocarina!\0Operation Wonder Battle\0Operation Union Battle\0Operation Follow Me\0Operation Recover\0Designate Target\0Designate Skill\0Assemble\0Standby\0Everyone gather!\0Let's scatter!\0Change Equipment";

char* chatMenuTag = "Skill Usage     \0Strategy        \0Members         ";

char* chatMenuHelp[19] = {
    "Use both physical and magical\0attack skills in this battle.\0(If no skills, use items instead.)",
    "Use recovery skills.\0(If no skills, use items instead.)",
    "Use weakening skills on enemies.\0(If no skills, use items instead.)",
    "Use strengthening skills on\0allies.\0(If no skills, use items instead.)",
    "Do not use skills or items.",
    "Use physical attack skills in this\0battle.",
    "Use magical attack skills in this\0battle.\0(If no skills, use items instead.)",
    "Use Sprite Ocarina.",
    "Attack the closest enemy. \0Do not use skills or items.",
    "Everyone attack the same enemy.\0Do not use skills or items.",
    "Assemble and move in formation.\0If enemies close by, attack.\0Do not use skills or items.",
    "Do not move and recover yourself.",
    "Choose target to attack",
    "Choose skill to be used.",
    "Assemble everyone.",
    "Allies will be on their own.",
    "Select member you want to command.",
    "Change equipment of selected\0party member.",
    "Use recovery skills.\0(If no skills, use items instead.)",
};

char* chatMenuWarn[3] = {
    "There is no skill you can use.\0\0",
    "Equipment cannot be changed\0while performing skills.",
    "Cannot change equipment.",
};

char* chatActionStr[1] = {
    ", \0attack \0yourself!\0 on \0use \0Everyone, \0\0come here!\0standby!\0first Aid!\0!",
};

char* skillMenuTag = "Attack          \0Magic           \0Recovery        \0Strengthen      \0Weaken          \0Data Drain      ";

char* skillMenuHelp[3] = {
    "You cannot use Skills in towns.\0",
    "Not enough SP.\0\0",
    "I promised.\0I can't use it.\0\0Cannot use Data Drain.",
};

char* itemMenuTag = "Items           \0Scrolls         \0Books           \0Treasure        \0Equipment       \0Key Items       ";

char* impItemMenuTag = "Event Item      \0Grunty Food     \0Virus Core      \0Book of 1000    ";

char* itemMenuHelp[10] = {
    "You cannot use this item.",
    "You cannot use this item in towns.",
    "You can only use this item in\0fields.",
    "You can only use this item in\0dungeons.",
    "You cannot use this item here.\0\0",
    "You cannot use it during battle.",
    "How many do you wish to discard?",
    "Discard ",
    "You can only use this item\0in towns.",
    "Return to the field.",
};

char* targetMenuInfo = "Select target you wish to use \0.";

char* targetMenuWarn = "No target in range.";

char* targetMenuDrainWarn = "Cannot data drain!\0Must #YPROTECT BREAK#W the enemy!";

char* dataDrainWarn = "#YViral infection#W has spread!\0#YData drain out of control!#W\0Everyone's #YHP and SP has recovered#W!\0#YPhysical Attack#W is down!\0#YPhysical Defense#W is down!\0#YPhysical Accuracy#W is down!\0#YMagical Attack#W is down!\0#YMagical Defense#W is down!\0#YMagical Accuracy#W is down!\0#YDuk Lei#W is cast!\0#YSuvi Lei#W is cast!\0#YDek Do#W is cast!\0#YMiu Lei#W is cast!\0#YRanki Lei#W is cast!\0#YMumyn Lei#W is cast!\0#YMaj Lei#W is cast!\0#YDuk Lei#W is cast on all!\0#YSuvi Lei#W is cast on all!\0#YDek Do#W is cast on all!\0#YMiu Lei#W is cast on all!\0#YRanki Lei#W is cast on all!\0#YMumyn Lei#W is cast on all!\0#YMaj Lei#W is cast on all!\0#YHP is drained#W from all!\0#YSP is drained#W from all!\0#Y200 EXP#W is lost!\0#Y400 EXP#W is lost!\0#Y600 EXP#W is lost!\0#Y800 EXP#W is lost!\0#Y1000 EXP#W is lost!\0Everyone's #YHP and SP is 1#W!\0 disappeared!\0#RSYSTEM ERROR#W\0But nothing happened.";

char* dataDrainEvolutionStr[11][4] = {
    { "!!!!!\0The bracelet is shining...!!!", "Bracelet enhanced by Book of 1000!", "#GRyu Book I#W is generated\0by the bracelet.", "#GRyu Book I#W is added to the\0#YKey Items#W list." },
    { "!!!!!\0The bracelet is shining...!!!", "Bracelet enhanced by Book of 1000!", "#GRyu Book II#W is generated\0by the bracelet.", "#GRyu Book II#W is added to the\0#YKey Items#W list." },
    { "!!!!!\0The bracelet is shining...!!!", "Bracelet enhanced by Book of 1000!", "#GRyu Book III#W is generated\0by the bracelet.\0\0", "#GRyu Book III#W is added to the\0#YKey Items#W list." },
    { "!!!!!\0The bracelet is shining...!!!", "Bracelet enhanced by Book of 1000!", "#GRyu Book IV#W is generated\0by the bracelet.", "#GRyu Book IV#W is added to the\0#YKey Items#W list." },
    { "!!!!!\0The bracelet is shining...!!!", "Bracelet enhanced by Book of 1000!", "#GRyu Book V#W is generated\0by the bracelet.", "#GRyu Book V#W is added to the\0#YKey Items#W list." },
    { "!!!!!\0The bracelet is shining...!!!", "Bracelet enhanced by Book of 1000!", "#GRyu Book VI#W is generated\0by the bracelet.", "#GRyu Book VI#W is added to the\0#YKey Items#W list." },
    { "!!!!!\0The bracelet is shining...!!!", "Bracelet enhanced by Book of 1000!", "#GRyu Book VII#W is generated\0by the bracelet.\0\0", "#GRyu Book VII#W is added to the\0#YKey Items#W list." },
    { "!!!!!\0The bracelet is shining...!!!", "Bracelet enhanced by Book of 1000!", "#GRyu Book VIII#W is generated\0by the bracelet.\0", "#GRyu Book VIII#W is added to the\0#YKey Items#W list." },
    { "!!!!!\0The bracelet is shining...!!!", "Bracelet enhanced by Book of 1000!", "You may now use #YDrain Arc#W.\0\0", "Use it by selecting from\0#YData Drain#W in the Skill Menu." },
    { "!!!!!\0The bracelet is shining...!!!", "New enhancement by Book of 1000!", "You may now use #Y2128 Drain#W.\0", "Use it by selecting from\0#YData Drain#W in the Skill Menu." },
    { "!!!!!\0The bracelet is shining...!!!", "Final enhancement by Book of 1000!", "You may now use #YDrain Heart#W.", "Use it by selecting from\0#YData Drain#W in the Skill Menu." },
};

char* statusBeffStr[5] = {
    "Added Effect During Battle\0Possible chance of draining the\0opponent's HP.\0Life Drain",
    "Added Effect During Battle\0Possible chance of draining the\0opponent's SP.\0Skill Drain",
    "Added Effect During Battle\0Possible chance of inflicting double\0damage.\0Critical Hit",
    "Added Effect During Battle\0Possible chance of placing opponent\0near death.\0Death",
    "Added Effect During Battle\0Possible chance of receiving\0no damage from enemy attacks.\0No Damage\0",
};

char* statusMenuStr[6] = {
    "Level           EXP             Money           Class           ",
    "Physical:       Magical:        Attack          Defense         Accuracy        Evade           Others:         ",
    "Skills:         ",
    "Added Effects:  ",
    "Equipment:      ",
    "Items           ",
};

char* statusClassStr = "Twin Blade\0Blademaster\0Heavy Blade\0Heavy Axeman\0Long Arm\0Wavemaster";

char* statusMenuHelp[5][15] = {
    { "Equipped Weapon\0\x81\xA2 button: view status of weapon.", "Equipped Head Armor\0\x81\xA2 button: view status of armor.", "Equipped Body Armor\0\x81\xA2 button: view status of armor.", "Equipped Hand Armor\0\x81\xA2 button: view status of armor.", "Equipped Leg Armor\0\x81\xA2 button: view status of armor.", "", "", "", "", "", "", "Attack power.", "Defend against opponent's\0attacks.", "Attack accuracy.", "Evade opponent's attack." },
    { "", "", "", "", "", "", "", "", "", "", "", "Magic power.", "Defense against opponent's\0magics.", "Magic accuracy.\0", "Evade opponent's magics." },
    { "", "", "", "", "", "", "", "", "", "", "", "Affects Earth Element\0attack and defense.", "Affects Water Element\0attack and defense.", "Affects Fire Element\0attack and defense.", "Affects Wood Element\0attack and defense." },
    { "", "", "", "", "", "", "", "", "", "", "", "Affects Thunder Element\0attack and defense.", "Affects Darkness Element\0attack and defense.", "Prevents curse, sleep, charm,\0confusion, and magic down.", "Prevents poison, paralysis, slow,\0physical, and element down." },
    { "\x81\xA2 button: view status.", "\x81~ button: change equipment.\0\x81\xA2 button: view status.", "", "", "", "", "", "", "", "", "", "Attack power.", "Defend against opponent's\0attacks.", "Attack accuracy.", "Evasion against opponent's\0attacks." },
};

char* equipChangeStr[5] = {
    "Equipped        Weapon:         Available       Weapon:         ",
    "Equipped        Head Armor:     Available       Head Armor:     ",
    "Equipped        Body Armor:     Available       Body Armor:     ",
    "Equipped        Hand Armor:     Available       Hand Armor:     ",
    "Equipped        Leg Armor:      Available       Leg Armor:      ",
};

// Unused; retail's link dropped it
char* equipMenuHelp[5];

char* equipMenuWarn[2] = {
    "Cannot hold more than 40 different\0items.\0Unable to change equipment.",
    "Cannot hold more than 99 of this\0item.\0Unable to change equipment.",
};

char* partyMenuHelp[3] = {
    "Add players with member address\0to your party.\0\0",
    "Remove member from party.",
    "Disband party and part with\0all members.",
};

char* partyMenuWarn[5] = {
    "You can only form parties in towns.",
    "You cannot use this command\0unless in a party.\0\0",
    "Only 3 members to a party.\0Please remove current member by\0choosing \"Remove\" or \"Disband\".",
    "There are no members to join\0your party.",
    "There is no response to the\0Flash Mail.\0Player is absent from The World.",
};

char* partyInMenuInfo[2] = {
    "Add \0 to your party.",
    "Calling party member.\0Please standby.",
};

char* partyOutMenuInfo[2] = {
    "Remove \0 from your party.",
    "Removing all members.",
};

char* gateoutMenuInfo = "Return to town.\0";

char* logoutMenuInfo = "Log Out and return to Log In Screen.";

char* inBattleMenuWarn = "Cannot use during battle.";

char* getItemMenuStr = "You now have \0You already have 99 \0You can only have 40 different items.\0Exchange with a current item?\0Gave up \0Discarded \0's member address!\0#W is added to the Word List.\0It is added to #YKey Items#W.\0and now have \0Give up \0Discard \0#W for ";

char* getTrapMenuStr = "Set off trap!\0Critical damage from #YExplosion#W!\0#YPoison Gas#W blow!\0#YCursed Gas#W blow!\0But nothing happened.";

char* getSkillMenuStr = "Received effects of #Y";

char* timeIdolMenuHelp[4] = {
    "#YOutside the Ranking#W",
    "#YRanked In#W\0\0\0",
    "Renewed \0 #Wrecord.\0Received rank of ",
    "Current time: #R",
};

char* timeIdolMenuStr = "#YFirst Place\0#YSecond Place\0#YThird Place\0#YFourth Place\0#YFifth Place\0#YDivine Emperor#W.\0#YLightning Noble#W.\0#YSupersonic Hawk#W.\0#YQuicksilver Wolf#W.\0#YHigh Speed Tiger#W.";

char* timeIdolRankDefStr[10] = {
    "Balmung",
    "00:02:12",
    "Orca",
    "00:02:26",
    "Sieg",
    "00:02:54",
    "Highlander",
    "00:03:38",
    "NOG",
    "00:04:45",
};

char* fountainMenuHelp[29] = {
    "This spring has a strange feel.\0Maybe I should throw in a\0weapon or a piece of armor.",
    "You have nothing to throw in.\0\0\0",
    "Throw in #G",
    " #Wwas thrown in.",
    "Did you lose a Golden Axe?\0Or was it a Silver Axe?",
    "A Golden Axe you say?",
    "A Silver Axe you say?",
    "What?! Neither one?",
    "Hmmm...\0",
    "Let's see... then is it this?\0\0\0",
    "Just between us...",
    "With a weapon of this level,\0there's nothing I can do.",
    "Go to a level much more difficult\0and ask Grandpa.",
    "In consolation, take this...",
    "Till next time.\0Goodbye...",
    "Was it a Golden Axe you dropped?\0Or was it a Silver Axe?",
    "A Golden Axe you say?",
    "A Silver Axe you say?",
    "What?! Neither one?",
    "Hmmm...\0",
    "Let's see... then is it this?\0\0\0",
    "Just between us...",
    "With a weapon of this level,\0There's nothing I can do.",
    "You'll have to go to a spring\0in a stronger server.",
    "In consolation, take this...",
    "See you later, alligator...",
    "All right!\0This item is way better\0than before.\0",
    "Looks like it changed into\0something better.",
    "Hmm... did this item get\0weaker?",
};

char* fountainMenuStr = "Neither         Golden Axe      Silver Axe      ";

char* fountainNameStr = "Monsieur Lv. 1\0Monsieur Lv. 2\0Monsieur Lv. 3\0Monsieur Lv. 4\0Monsieur Lv. 5\0Grandpa Lv. 1\0Grandpa Lv. 2\0Grandpa Lv. 3\0Grandpa Lv. 4\0Grandpa Lv. 5";

char* breederMenuStr = "About Grunties  \0About Food      \0About Breeding  ";

char* breedingMenuStr = "Size            Body Odor       Rebel           Brutality       Intelligence    Purity          ";

char* breedingMenuHelp[2] = {
    "There is no food.",
    "Give ",
};

char* tradeMenuStr = "%9%A%9%A%9%A%9%A        Approve         ";

char* tradeMenuHelp[7] = {
    "Please select an item from the \0item list presented by the trader.",
    "Select item(s) to trade with.\0You can trade if the word \0\"Approve\" lights up.",
    "Trade under these conditions?\0\0\0",
    "There is no item to trade.",
    "You cannot trade because you \0will exceed item type limit of 40.",
    "You cannot trade because you \0will exceed the limit of 99 \0items of the same type.",
    "Select number to give.",
};

char* presentMenuHelp[6] = {
    "Select number to give.",
    "Give \0\0\0\0\0\0\0\0\0\0",
    "No items you can give.",
    " received \0\0\0\0\0",
    " equipped ",
    " used ",
};

char* shopStr = "Money           Possess         Store           Withdraw        In Storage      Give            Discard         ";

char* sellMenuHelp[2] = {
    "How many will you sell?",
    "Selling \0 #Wat \0GP.",
};

char* buyMenuHelp[5] = {
    "How many will you buy?",
    "Buying \0 #Wat \0 GP.",
    "Not enough money.",
    "You cannot buy because you \0will exceed the item type limit\0of 40.",
    "You cannot buy because you \0will exceed the limit of 99 \0items of the same type.",
};

char* itemDepositMenuHelp[4] = {
    "How many will you store?",
    "Storing ",
    "You can only store 99 different\0item types.",
    "You have already stored 99 of\0this item.",
};

char* itemDrawMenuHelp[4] = {
    "How many are you withdrawing?\0\0\0",
    "Withdrawing \0\0\0",
    "You cannot withdraw because you \0will exceed the item type limit\0of 40.",
    "You cannot withdraw because you \0will exceed the limit of 99 \0items of the same type.",
};

char* recordMenuStr = "slot 1          slot 2          Unused          Data            MEMORY CARD     ";

char* clearFlagStr[4] = {
    "You now have the Data Flag for\0.hack//INFECTION.\0Save?",
    "You now have the Data Flag for\0.hack//???.\0Save?",
    "You now have the Data Flag for\0.hack//???.\0Save?",
    "You now have the Data Flag for\0.hack//???.\0Save?",
};

char* gateMenuHelp[5] = {
    "Randomly combine to form keyword.",
    "Enter keyword by hand.",
    "Lists of words from events.",
    "History of keywords entered at\0random or by hand.",
    "Move to different town (server).",
};

char* gtNewInfo[3] = {
    "Select word for Part A.",
    "Select word for Part B.",
    "Select word for Part C.",
};

char* gtHackInfo = "#RPROTECTED#W\0You cannot warp to this area.";

char* gtMenuInfo = "Warp to";

char* gtNewStr0 = "Warp            \0Cancel          \0Battle Level:   \0Element:        \0Earth           \0Water           \0Fire            \0Wood            \0Thunder         \0Darkness        ";

char* gtNewStr1[12] = {
    "Field Type",
    "Dungeon",
    "Weather",
    "Ground Level",
    "Structures",
    "Area Level",
    "Monsters",
    "Items",
    "Magic Portals",
    "Part A",
    "Part B",
    "Part C",
};

char* gtTownMenuStr = " \x83\xA2 Server\0 \x83\xA6 Server\0 \x83\xA9 Server\0 \x83\xB0 Server\0 \x83\xB6 Server";

char* gtTownMenuHelp[5] = {
    "Warp to \x83\xA2 Server's root town,\0Aqua Capital Mac Anu.",
    "Warp to \x83\xA6 Server's root town\0Highland City Dun Loireag.",
    "Warp to \x83\xA9 Server's root town\0Cultural City Carmina Gadelica.",
    "Warp to \x83\xB0 Server's root town,\0Aerial City Fort Ouph",
    "Warp to \x83\xB6 Server's root town,\0Relic City Lia Fail.",
};

char* serverStr = "\x83\xA2\0\x83\xA6\0\x83\xA9\0\x83\xB0\0\x83\xB6\0";

char* gtHackStr = "Rotate          Add/Subtract    Execute         Cancel          ";

char* gtTownMenuWarn = "No servers have been registered.";

char* gtListMenuWarn = "No area codes are registered.";

// Unused; retail's link dropped it
char* addAreaCodeStr;

char* deadInfo = "Cannot be used while dead.";

char* showMapInfo = "Fairies are investigating the map.";

char* statusUpStr = "increased by \0 decreased by \0Physical Attack \0Physical Defense \0Physical Accuracy \0Physical Evasion \0Magical Attack \0Magical Defense \0Magical Accuracy \0Magical Evasion \0Earth Element \0Water Element \0Fire Element \0Wood Element \0Thunder Element \0Darkness Element \0HP \0SP ";

char* trapDischargeStr = "Disarmed trap.\0\0";

char* puccigusoCallWarnStr = "There are no Grunties you can\0call in this server.";

char* installWarnStr = "#RINSTALLATION ERROR#W\0Character data overwrite is\0forbidden.";

char* tpcTalkStr = "I'll trade \0 #Wfor ";

char* helpStr[4] = {
    ": Talk",
    ": Attack",
    ": Investigate",
    ": Destroy",
};

char* cheatHpStr = "01*#4>67%:";

char* newMailStr = "You have new mail.";

char* kyviaStatusStr = "Physical Tol.\0Magic Tol.\0Earth Tol.\0Water Tol.\0Fire Tol.\0Wood Tol.\0Thunder Tol.\0Darkness Tol.";

char* gateWordListMsg[133] = {
    "Dummy",
    "Dummy",
    "Dummy",
    "Dummy",
    "Dummy",
    "Dummy",
    "Dummy",
    "Dummy",
    "Dummy",
    "Dummy",
    "Dummy",
    "Dummy",
    "Dummy",
    "Dummy",
    "Area revealed by Orca.\0For beginners.",
    "Area revealed by BlackRose.\0Very suspicious...\0\0",
    "Area written in e-mail from\0Roy@BANDAI. Unlock the mystery\0behind the Aerial Fleet!",
    "Area posted on the Board where\0the girl like figure was\0witnessed.",
    "Area from Mia's mail.\0Told to come alone.",
    "Area known as the \"Protected Area\"\0according to a post on the Board.",
    "Area posted on the Board where\0the girl like figure was\0witnessed.",
    "Area invited to by Elk.",
    "Area revealed by Mistral.\0Rumored to be dangerous.",
    "Area revealed from BlackRose's\0investigation.",
    "Area revealed by Bob.",
    "Area revealed by Linda.",
    "Area designated to meet up with\0friend of Alf, who is missing;\0and contacted by BlackRose.",
    "Area where Meg's friend is\0missing. It was erased from the\0Board, but Helba e-mailed you.",
    "Area challenged by the Golden\0Goblin to play tag.\0First Round",
    "Area for beginners written on\0the Board.",
    "Area where you are asked to\0bear witness by Piros when\0he defeats the monster.",
    "Area where recovery item to\0heal Piros is hidden.",
    "According to the Board, \0Kotetsu Sword is located here.",
    "Keyword in Gardenia's Fan Club\0post.",
    "Area invited to by Gardenia.",
    "According to the Board,\0Spiral Edge is located here.",
    "There might be a hidden item.\0\0\0",
    "There might be a hidden item.\0\0\0",
    "There might be a hidden item.\0\0\0",
    "Area challenged by the Golden\0Goblin to play tag.\0Second Round",
    "Area challenged by the Golden\0Goblin to play tag.\0Third Round",
    "Area challenged by the Golden\0Goblin to play tag.\0Fourth Round",
    "Area challenged by the Golden\0Goblin to play tag.\0Fifth Round",
    "Keyword in an anonymous e-mail.\0Might get information about \0comatose players...",
    "Area posted on the Board where\0the girl like figure was\0witnessed.",
    "New protected area posted on\0the Board.",
    "Area requested by Lios to\0investigate.\0Data pollution is spreading.",
    "Area written in Aura's e-mail.\0Is this where she is...?",
    "Area written in e-mail from Linda.\0Balmung headed there while\0investigating Orca's tracks.",
    "According to 01,  Wiseman, who has\0knowledge about the Epitaph of\0Twilight is in this area.",
    "Area where Spark Blade is hidden.\0Trade it with Wiseman for info on\0Epitaph of Twilight.",
    "Area posted on the Board where\0a mysterious figure was witnessed.",
    "Area revealed by wandering AI\0Plaird.\0Net Slum seems to be here...",
    "Area challenged by the Golden\0Goblin to play tag.\0Sixth Round",
    "Area challenged by the Golden\0Goblin to play tag.\0Seventh Round\0",
    "Area challenged by the Golden\0Goblin to play tag.\0Eighth Round",
    "Area challenged by the Golden\0Goblin to play tag.\0Ninth Round",
    "Area challenged by the Golden\0Goblin to play tag.\0Tenth Round",
    "Area in the Board's thread.\0Nuke Usagimaru Show will be shown.\0\0",
    "Area where Marlo instructed\0#0 to come alone.",
    "According to the Board thread,\0Trading Convention will be held\0at B1 floor of the dungeon.",
    "Area written in Piros' e-mail.\0The cat that made him suffer\0is here.",
    "Area invited to by Gardenia",
    "Area invited to by Sanjuro.\0Good swords are located here.",
    "According to the Board, Level 10\0Bind is located here...\0Seems like a hoax though...",
    "Area invited to by Moonstone",
    "Area written in e-mail from\0Roy@BANDAI. Unlock the mystery\0behind the Aerial Fleet!",
    "Dummy",
    "There might be a hidden item.\0\0\0",
    "There might be a hidden item.\0\0\0",
    "There might be a hidden item.\0\0\0",
    "According to the Board, an area\0where Orca was investigating.",
    "Area designated by Helba.\0To meet her you must go alone.",
    "According to Helba's research,\0this area's capacity is expanding.\0Possibly one of the 8 Phases.\0",
    "Area requested by Lios to\0investigate.\0Data pollution is advancing.",
    "Must get the Virus Core without\0data drain in order to get help\0from Lios.",
    "Known as the Cursed Area from\0a post on the Board.",
    "Area posted on the Board where\0a mysterious room was witnessed.\0",
    "Area challenged by the Golden\0Goblin to play tag.\0Eleventh Round",
    "Area challenged by the Golden\0Goblin to play tag.\0Twelfth Round\0",
    "Area challenged by the Golden\0Goblin to play tag.\0Thirteenth Round",
    "Area challenged by the Golden\0Goblin to play tag.\0Fourteenth Round",
    "Area challenged by the Golden\0Goblin to play tag.\0Fifteenth Round",
    "Area invited to by Nuke.",
    "Keyword from a post on the Board.\0Necrotic Eye that Marlo is looking\0for seems to be here.",
    "Area in Rachel's item delivery\0mail. The client is waiting in\0the dungeon.",
    "Area revealed by Piros.\0Rare item is found if you cast\0a spell in the dungeon...",
    "Area invited to by Gardenia.",
    "Area invited to by Sanjuro.\0Master Sword Quiz Dungeon is\0located.",
    "Area invited to by Moonstone.\0Moon Knife is hidden here.",
    "Keyword in a post on the Board.\0Ryoko Terashima is waiting for\0help.",
    "Area written in e-mail from\0Roy@BANDAI. Unlock the mystery\0of the Floating Creature!",
    "There might be a hidden item.\0\0\0",
    "There might be a hidden item.\0\0\0",
    "There might be a hidden item.\0\0\0",
    "There might be a hidden item.\0\0\0",
    "There might be a hidden item.\0\0\0",
    "There might be a hidden item.\0\0\0",
    "There might be a hidden item.\0\0\0",
    "There might be a hidden item.\0\0\0",
    "Area requested by Lios to\0investigate.",
    "Area revealed by Spiritas, an\0inhabitant of Net Slum.\0There is a mysterious room.",
    "According to Wiseman's plan, area\0designated to defeat the \"Wave\"\0using the vaccine program.",
    "Area revealed by Jinn, an\0inhabitant of Net Slum.",
    "Area revealed by Sconk, an\0inhabitant of Net Slum.",
    "Area revealed by Culhwh, an\0inhabitant of Net Slum.",
    "Area revealed by Dorin, an\0inhabitant of Net Slum.",
    "According to Helba, sudden surge\0in data is confirmed in this area.",
    "Area revealed by Tartarga, an\0inhabitant of Net Slum.\0Wandering AI Harald headed here.",
    "Area challenged by the Golden\0Goblin to play tag.\0Sixteenth Round",
    "Area challenged by the Golden\0Goblin to play tag.\0Seventeenth Round",
    "Area challenged by the Golden\0Goblin to play tag.\0Eighteenth Round",
    "Area challenged by the Golden\0Goblin to play tag.\0Nineteenth Round",
    "Area challenged by the Golden\0Goblin to play tag.\0Twentieth Round",
    "Area invited to by Moonstone.\0\0\0",
    "Area invited to by Marlo.",
    "Area with job request from\0Rachel's Rescue Service.",
    "Area invited to by Piros to defeat\0an evil player.",
    "There might be a hidden item.\0\0\0",
    "There might be a hidden item.\0\0\0",
    "Keyword on the Board.\0Bear and Mimiru are meeting here.",
    "Keyword on the Board.\0A red wand is witnessed here.",
    "Keyword on the Board.\0A player is calling for Subaru.\0Will she appear?",
    "Area invited by Terajima Ryoko.\0There is an interesting item.",
    "Area invited by both BlackRose\0and Terajima Ryoko.\0I have a bad feeling about this...",
    "Keyword from Aura's mail.\0A new life is about to be born in\0this area.",
    "Dummy Message\0\0\0",
    "Dummy Message\0\0\0",
    "Dummy Message\0\0\0",
    "Dummy Message\0\0\0",
    "Dummy Message\0\0\0",
    "Dummy Message\0\0\0",
    "Dummy Message\0\0\0",
};

char* epitaphStr0X[1] = {
    "It is illegible.",
};
