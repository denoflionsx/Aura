// Field, item and character messages (mode, speaker, three lines)

ccEvMsgData weaponMsg_01[3] = {
    { 0x100, 0, "Welcome. This is the Weapon Shop.\0\0" },
    { 0x1, 0, "You can use special skills by\0equipping weapons and armor.\0" },
    { 0, 0, "When you buy equipment pay\0attention to the skills, as well as\0the parameters." },
};

ccEvMsgData* weaponMsg[imoq::kServerCount] = {
    weaponMsg_01, weaponMsg_01, weaponMsg_01, weaponMsg_01, weaponMsg_01,
};

ccEvMsgData fairyMsg_01[4] = {
    { 0x100, 0, "Welcome. You can store unused\0items here.\0" },
    { 0x1, 0, "You can store up to 198 different\0types of items.\0" },
    { 0x1, 0, "Up to 99 of each item can be stored.\0\0" },
    { 0, 0, "You can withdraw the stored items\0at any Elf's Haven.\0" },
};

ccEvMsgData* fairyMsg[imoq::kServerCount] = {
    fairyMsg_01, fairyMsg_01, fairyMsg_01, fairyMsg_01, fairyMsg_01,
};

ccEvMsgData itemMsg_01[3] = {
    { 0x100, 0, "Be prepared!! We've got many types\0of medicine for your health needs!\0" },
    { 0x1, 0, "It's common sense to take along\0plenty of healing medicine.\0" },
    { 0, 0, "If you have SP recovery medicine,\0you'll never have to worry about\0overusing your skills!" },
};

ccEvMsgData* itemMsg[imoq::kServerCount] = {
    itemMsg_01, itemMsg_01, itemMsg_01, itemMsg_01, itemMsg_01,
};

ccEvMsgData magicMsg_01[3] = {
    { 0x100, 0, "Welcome! Can I interest you in some\0magic scrolls?\0" },
    { 0x1, 0, "Scrolls are one-time use only, but\0it won't waste SP!\0" },
    { 0, 0, "It's also good to buy element\0skills you don't have.\0" },
};

ccEvMsgData* magicMsg[imoq::kServerCount] = {
    magicMsg_01, magicMsg_01, magicMsg_01, magicMsg_01, magicMsg_01,
};

ccEvMsgData recordMsg_01[2] = {
    { 0x100, 0, "Welcome! How about saving your\0adventure?\0" },
    { 0, 0, "I can save your data. Don't forget\0to stop by often during your\0adventure." },
};

ccEvMsgData* recordMsg[imoq::kServerCount] = {
    recordMsg_01, recordMsg_01, recordMsg_01, recordMsg_01, recordMsg_01,
};

ccEvMsgData breedMsg_01[5] = {
    { 0x100, 0, "Welcome to Dun Loireag Grunty Ranch.\0\0" },
    { 0x1, 0, "Here you can feed the young of the\0legendary Grunty.\0" },
    { 0, 0, "It's always hungry. Please get its\0food from the fields and the\0dungeons." },
    { 0x1, 0, "The Grunty Flute only calls a\0Grunty raised in the same town as\0the server you are in." },
    { 0, 0, "Basically, you can only call a\0Grunty raised in \x83\xA6 server while\0you are in \x83\xA6 server." },
};

ccEvMsgData breedMsg_02[5] = {
    { 0x100, 0, "Welcome to Carmina Gadelica Grunty\0Ranch.\0" },
    { 0x1, 0, "Here you can feed the young of the\0legendary Grunty.\0" },
    { 0, 0, "It's always hungry. Please get its\0food from the fields and the\0dungeons." },
    { 0x1, 0, "The Grunty Flute only calls the\0Grunty raised in the same town as\0the server you are in." },
    { 0, 0, "Basically, you can only call a\0Grunty raised in \x83\xA9 server while\0you are in \x83\xA9 server." },
};

ccEvMsgData breedMsg_03[5] = {
    { 0x100, 0, "Welcome to Fort Ouph Grunty Ranch.\0\0" },
    { 0x1, 0, "Here you can feed the young of the\0legendary Grunty.\0" },
    { 0, 0, "It's always hungry. Please get its\0food from the fields and the\0dungeons." },
    { 0x1, 0, "The Grunty Flute only calls a\0Grunty raised in the same town as\0the server you are in." },
    { 0, 0, "Basically, you can only call a\0Grunty raised in \x83\xB0 server while\0you are in \x83\xB0 server." },
};

ccEvMsgData breedMsg_04[5] = {
    { 0x100, 0, "Welcome to the Lia Fail Grunty\0Ranch.\0" },
    { 0x1, 0, "Here you can feed the young of the\0legendary Grunty.\0" },
    { 0, 0, "It's always hungry. Please get its\0food from the fields and the\0dungeons." },
    { 0x1, 0, "The Grunty Flute only calls a\0Grunty raised in the same town as\0the server you are in." },
    { 0, 0, "Basically, you can only call a\0Grunty raised in \x83\xB6 server while\0you are in \x83\xB6 server." },
};

ccEvMsgData* breedMsg[imoq::kServerCount] = {
    breedMsg_01, breedMsg_01, breedMsg_02, breedMsg_03, breedMsg_04,
};

ccEvMsgData breedTeachMsg0[6] = {
    { 0x1, 0, "They have been revered as divine\0beings and are known as \"Sitters\"\0in this world." },
    { 0x1, 0, "Their numbers have dwindled and are\0considered to be endangered.\0" },
    { 0x1, 0, "It's even more rare to see a young\0one these days... A person is\0lucky to be able to raise one.\0" },
    { 0x1, 0, "Grunties wandering in the town are\0wild, and won't accept your food.\0" },
    { 0x1, 0, "This is because they are adults.\0\0" },
    { 0, 0, "Give the food you've gathered to\0this child.\0" },
};

ccEvMsgData breedTeachMsg1[5] = {
    { 0x1, 0, "I'm sure you've noticed already,\0but food grows in each area.\0" },
    { 0x1, 0, "Gather food items in the fields and\0dungeons and feed them to the\0Grunty." },
    { 0x1, 0, "If you talk to a Grunty, it'll tell\0you what it wants, so please give\0it what it asks for." },
    { 0x1, 0, "It will eat whatever you give it,\0but there's no way to tell how it\0will mature." },
    { 0, 0, "Then again, it may be a good idea\0to feed them different types of\0foods." },
};

ccEvMsgData breedTeachMsg2[5] = {
    { 0x1, 0, "A Grunty will become an adult if\0you feed it enough.\0" },
    { 0x1, 0, "As it matures, its body size will\0increase and it will talk\0differently." },
    { 0x1, 0, "At first, its requests will be\0vague, but as it matures, it will\0be more specific." },
    { 0x1, 0, "In the beginning, just feed it.\0\0" },
    { 0, 0, "Once the requests become more\0specific, you should probably feed\0it what it wants." },
};

ccEvMsgData breedTeachMsg3[4] = {
    { 0x1, 0, "Grunties have been revered as\0divine beings and known as\0\"Sitters\" in this world." },
    { 0x1, 0, "Their numbers have dwindled and\0they are considered to be\0endangered." },
    { 0x1, 0, "It's even more rare to see a young\0one these days... A person is lucky\0to be able to raise one.\0" },
    { 0, 0, "Grunties wandering in the town are\0wild, and won't accept your food.\0" },
};

ccEvMsgData* breedTeachMsgTbl[3] = {
    breedTeachMsg0,
    breedTeachMsg1,
    breedTeachMsg2,
};

ccEvMsgData* breedTeachMsgTbl2[3] = {
    breedTeachMsg3,
    breedTeachMsg1,
    breedTeachMsg2,
};

ccEvMsgData pgAdultTalkMsg[6] = {
    { 0x1, 0, "The rules of the Flag Race are\0simple. Ride on your Grunty and get\0the 3 flags in the town." },
    { 0x1, 0, "The basic controls of riding your\0Grunty do not change. Quit the race\0by pushing the \x81\x9B button.\0" },
    { 0x1, 0, "Flags are not in order, so you may\0grab them in any order.\0" },
    { 0x1, 0, "Choose your Grunty out of the three\0by looking at their specs and\0finding one that fits you." },
    { 0x1, 0, "Be careful of players walking about\0during the race.\0" },
    { 0, 0, "Avoiding them makes you go faster.\0\0" },
};

ccEvMsgData raceEntryMsg[2] = {
    { 0x1, 0, "Thank you for entering the\0Flag Race.\0" },
    { 0, 0, "Each race will cost 100GP.\0\0" },
};

ccEvMsgData raceResultMsg0[2] = {
    { 0x1, 0, "You did not make it into the\0rankings. Better luck next time!\0" },
    { 0, 0, "Please accept this consolation\0prize on our behalf.\0" },
};

ccEvMsgData raceResultMsg8[2] = {
    { 0x1, 0, "Congratulations! You just broke the\0record! You are the fastest Flagger\0in this town!" },
    { 0, 0, "This is special image data for\0players who have become number one\0for the first time." },
};

ccEvMsgData raceResultMsg1[2] = {
    { 0x1, 0, "Congratulations! You have just\0surpassed your own record!\0" },
    { 0, 0, "Please accept the prize for first\0place.\0" },
};

ccEvMsgData raceResultMsg2[2] = {
    { 0x1, 0, "Oh! Very close! You ranked in\0second place. You almost have the\0fastest time." },
    { 0, 0, "Please accept the prize for second\0place.\0" },
};

ccEvMsgData raceResultMsg3[2] = {
    { 0x1, 0, "Amazing speed. You ranked in third\0place.\0" },
    { 0, 0, "Please accept the prize for third\0place.\0" },
};

ccEvMsgData raceResultMsg4[2] = {
    { 0x1, 0, "Oh, you were very close. You almost\0made it into the rankings.\0\0" },
    { 0, 0, "Please accept this consolation\0prize.\0" },
};

ccEvMsgData raceResultMsg5[2] = {
    { 0x1, 0, "Oh? All the prizes for this rank\0are gone.\0" },
    { 0, 0, "Please accept this prize instead.\0\0" },
};

ccEvMsgData raceResultMsg6[1] = {
    { 0, 0, "Please take this prize for first\0place as well.\0" },
};

ccEvMsgData raceResultMsg7[2] = {
    { 0x1, 0, "You have achieved the Grand Slam of\0the Flag Race! You are the fastest\0in all of the servers!" },
    { 0, 0, "For this outstanding achievement,\0we would like to present this\0to you." },
};

// The Flag Race results by placing (0 unplaced, 4 just outside, 5 prizes gone), then the
// extra first place, the Grand Slam and a first record
ccEvMsgData* raceResultMsgTbl[9] = {
    raceResultMsg0, raceResultMsg1, raceResultMsg2, raceResultMsg3, raceResultMsg4, raceResultMsg5, raceResultMsg6, raceResultMsg7, raceResultMsg8,
};

ccEvMsgData sysopeMsg[3] = {
    { 0x1, 0, "Thank you for playing \"The World.\"\0\0" },
    { 0x1, 0, "This area is currently unstable due\0to corrupted data configurations.\0" },
    { 0, 0, "Please return to the field\0immediately and Gate Out to\0the town." },
};

ccEvMsgData pcMsg0_00[1] = {
    { 0x100, 0, "Oh, ah... Hello...\0\0" },
};

ccEvMsgData pcMsg0_10[1] = {
    { 0, 0, "Um... I really don't like to talk\0much. There's nothing to talk about.\0\0" },
};

ccEvMsgData pcMsg0_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg0_01[1] = {
    { 0, 0, "Hel... hello... I'm not used to\0this...\0" },
};

ccEvMsgData pcMsg0_11[1] = {
    { 0, 0, "This is all new to me.\0\0" },
};

ccEvMsgData pcMsg0_21[1] = {
    { 0, 0, "People pick on me 'cuz I can be a\0little clumsy.\0" },
};

ccEvMsgData pcMsg0_02[2] = {
    { 0x1, 0, "I didn't know how to use the Chaos\0Gate when I started.\0" },
    { 0, 0, "But this guy named Orca showed me\0how... want to thank him sometime...\0" },
};

ccEvMsgData pcMsg0_12[2] = {
    { 0x1, 0, "I didn't know how to equip, so I\0asked Cima how, and I was told to\0pack up and leave \"The World.\"" },
    { 0, 0, "Online games have both cool people\0and rude people...\0" },
};

ccEvMsgData pcMsg0_22[2] = {
    { 0x1, 0, "Didn't you ever have to stay after\0school when you didn't finish your\0lunch?" },
    { 0, 0, "I hated carrots, so I snuck 'em\0into my backpack when the teacher\0wasn't looking. Heh heh." },
};

ccEvMsgData pcMsg0_03[1] = {
    { 0, 0, "I was surprised when the server\0went down. I didn't know that could\0happen." },
};

ccEvMsgData pcMsg0_13[1] = {
    { 0, 0, "Cima?! What? I'd never give her the\0time of day! Haha.\0" },
};

ccEvMsgData pcMsg0_23[1] = {
    { 0, 0, "The server suddenly crashed, and I\0just lost it! But it was cool 'cuz\0no one can see you freak out." },
};

ccEvMsgData pcMsg0_04[1] = {
    { 0, 0, "Seems like things are returning\0normal. I can get back to\0\x83\xA9 server now." },
};

ccEvMsgData pcMsg0_14[2] = {
    { 1, 0, "I'm running an errand right now.\0Cima told me to get some Healing\0Potions..." },
    { 0, 0, "She says that I'm dependable! We\0all gotta do what we gotta do.\0Heh heh heh..." },
};

ccEvMsgData pcMsg0_24[1] = {
    { 0, 0, "It's always night at \x83\xA9 Server, but\0my mom told me that I can't play at\0night." },
};

ccEvMsgData pcMsg0_05[1] = {
    { 0, 0, "There have been a lot of server\0problems lately... Is it always\0like this?" },
};

ccEvMsgData pcMsg0_15[2] = {
    { 1, 0, "Cima always asks me to get stuff,\0but she never pays me for it. :-(\0" },
    { 0, 0, "But if it's for Cima... I don't\0mind spending my life savings on\0her! Cima!!!" },
};

ccEvMsgData pcMsg0_25[1] = {
    { 0, 0, "People problems in real life and\0server problems in the game! My\0life is just full of problems!\0" },
};

ccEvMsgData pcMsg0_06[1] = {
    { 0, 0, "They say it's hackers... I wonder\0if it's really them?\0" },
};

ccEvMsgData pcMsg0_16[2] = {
    { 1, 0, "Cima is in a good mood these days,\0so she hasn't yelled at me in a\0while! :-)" },
    { 0, 0, "But it's lonely... :-( Cima! Please\0pick on me again!!!\0" },
};

ccEvMsgData pcMsg0_26[1] = {
    { 0, 0, "I think hackers got picked on when\0they were little. I kind of\0understand their feelings." },
};

ccEvMsgData pcMsg0_07[1] = {
    { 0, 0, "Lately, I just feel great playing\0this game.\0" },
};

ccEvMsgData pcMsg0_17[2] = {
    { 1, 0, "\"The World\" is back to normal and\0Cima is back to normal! And she's\0back to yelling at me again..." },
    { 0, 0, "Cima! I love you!!!\0\0" },
};

ccEvMsgData pcMsg0_27[2] = {
    { 1, 0, "Are you taking enough calcium? You\0get short tempered if you don't\0have enough calcium." },
    { 0, 0, "Maybe bullies don't take enough\0calcium.\0" },
};

ccEvMsgData* pcMsg0[48] = {
    pcMsg0_00, pcMsg0_10, pcMsg0_20, pcMsg0_01, pcMsg0_11, pcMsg0_21, pcMsg0_02, pcMsg0_12, pcMsg0_22, pcMsg0_03, pcMsg0_13, pcMsg0_23,
    pcMsg0_04, pcMsg0_14, pcMsg0_24, pcMsg0_05, pcMsg0_15, pcMsg0_25, pcMsg0_06, pcMsg0_16, pcMsg0_26, pcMsg0_07, pcMsg0_17, pcMsg0_27,
    pcMsg0_01, pcMsg0_01, pcMsg0_01, pcMsg0_01, pcMsg0_01, pcMsg0_01, pcMsg0_01, pcMsg0_01, pcMsg0_01, pcMsg0_01, pcMsg0_01, pcMsg0_01,
    pcMsg0_01, pcMsg0_01, pcMsg0_01, pcMsg0_01, pcMsg0_01, pcMsg0_01, pcMsg0_01, pcMsg0_01, pcMsg0_01, pcMsg0_01, pcMsg0_01, pcMsg0_01,
};

ccEvMsgData pcMsg1_00[1] = {
    { 0x100, 0, "Hi! What level are you?\0\0" },
};

ccEvMsgData pcMsg1_10[1] = {
    { 0, 0, "What? You wanna hear about my\0workout sessions? Later, OK?\0" },
};

ccEvMsgData pcMsg1_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg1_01[1] = {
    { 0, 0, "It's hard to level up... Or is it\0just me?\0" },
};

ccEvMsgData pcMsg1_11[2] = {
    { 0x1, 0, "I'm trying to work out more and\0stay healthy.\0" },
    { 0, 0, "I'm drinking protein right now, but\0it's so gross. Know of any way to\0make it go down easier?" },
};

ccEvMsgData pcMsg1_21[1] = {
    { 0, 0, "Anyway, listen. I always chicken\0out at the most crucial moments.\0What's wrong with me?" },
};

ccEvMsgData pcMsg1_02[1] = {
    { 0, 0, "This guy called Orca got me out of\0a bad situation once...\0" },
};

ccEvMsgData pcMsg1_12[2] = {
    { 0x1, 0, "I'm trying to work out more and\0stay healthy.\0" },
    { 0, 0, "I once went on this vigorous\0workout regimen and was\0hospitalized." },
};

ccEvMsgData pcMsg1_22[1] = {
    { 0, 0, "I tried to boost my confidence by\0being in a play, but I was so\0nervous I totally forgot my lines." },
};

ccEvMsgData pcMsg1_03[1] = {
    { 0, 0, "The server went down and all my\0hours of leveling up went down as\0well..." },
};

ccEvMsgData pcMsg1_13[2] = {
    { 0x1, 0, "I'm trying to work out more and\0stay healthy.\0" },
    { 0, 0, "I'm starting to become all muscle,\0but I heard that muscle made from\0protein is all fake muscle." },
};

ccEvMsgData pcMsg1_23[1] = {
    { 0, 0, "If I can't level up in the game,\0then I'll level up in real life by\0working out..." },
};

ccEvMsgData pcMsg1_04[1] = {
    { 0, 0, "\x83\xA9 opened again, so I'm going to\0level up like crazy.\0" },
};

ccEvMsgData pcMsg1_14[2] = {
    { 1, 0, "Never mind that, some guy at a TV\0station loved my workout, so I'm\0going to have my own show!" },
    { 0, 0, "And it's going to be called, \"Build\0Up 1, 2, 3 Workout! How About You?\"\0" },
};

ccEvMsgData pcMsg1_24[2] = {
    { 1, 0, "I'm thinking about showing off my\0work out to celebrate \x83\xA9 Server\0opening again!" },
    { 0, 0, "Build 'em up! Build 'em up! Muscle,\0muscle, muscle! Come on!\0" },
};

ccEvMsgData pcMsg1_05[1] = {
    { 0, 0, "With all these problems, I don't\0have the luxury of leveling up...\0" },
};

ccEvMsgData pcMsg1_15[2] = {
    { 1, 0, "Hey, did you see my show, \"Build\0Up 1, 2, 3 Workout\"?\0" },
    { 0, 0, "It got cancelled after only two\0shows... people just don't get the\0beauty of muscles!" },
};

ccEvMsgData pcMsg1_25[2] = {
    { 1, 0, "I think the server goes down every\0time I show off my workout.\0\0" },
    { 0, 0, "What, the server can't take my\0workout? It needs more muscles!\0\0" },
};

ccEvMsgData pcMsg1_06[1] = {
    { 0, 0, "Hackers must be responsible for why\0I can't increase my level!!!\0" },
};

ccEvMsgData pcMsg1_16[1] = {
    { 0, 0, "Are the hackers responsible for me\0getting flabby as well?!\0" },
};

ccEvMsgData pcMsg1_26[2] = {
    { 1, 0, "I'm getting really flabby these\0days. The guys think I'm getting\0chesty." },
    { 0, 0, "It feels kind of good though...\0\0" },
};

ccEvMsgData pcMsg1_07[1] = {
    { 0, 0, "Since I started forming parties\0with friends, who cares about\0leveling up? =)" },
};

ccEvMsgData pcMsg1_17[2] = {
    { 1, 0, "My real body has totally leveled\0down. My muscles are totally\0flabby now." },
    { 0, 0, "So, I started to take up sumo!\0\0" },
};

ccEvMsgData pcMsg1_27[2] = {
    { 1, 0, "Have you seen Solomon Grunty?\0\0\0" },
    { 0, 0, "I've got a new pair of pants\0for him...\0" },
};

ccEvMsgData* pcMsg1[48] = {
    pcMsg1_00, pcMsg1_10, pcMsg1_20, pcMsg1_01, pcMsg1_11, pcMsg1_21, pcMsg1_02, pcMsg1_12, pcMsg1_22, pcMsg1_03, pcMsg1_13, pcMsg1_23,
    pcMsg1_04, pcMsg1_14, pcMsg1_24, pcMsg1_05, pcMsg1_15, pcMsg1_25, pcMsg1_06, pcMsg1_16, pcMsg1_26, pcMsg1_07, pcMsg1_17, pcMsg1_27,
    pcMsg1_01, pcMsg1_01, pcMsg1_01, pcMsg1_01, pcMsg1_01, pcMsg1_01, pcMsg1_01, pcMsg1_01, pcMsg1_01, pcMsg1_01, pcMsg1_01, pcMsg1_01,
    pcMsg1_01, pcMsg1_01, pcMsg1_01, pcMsg1_01, pcMsg1_01, pcMsg1_01, pcMsg1_01, pcMsg1_01, pcMsg1_01, pcMsg1_01, pcMsg1_01, pcMsg1_01,
};

ccEvMsgData pcMsg2_00[1] = {
    { 0x100, 0, "Hey, hangin' in there?\0\0" },
};

ccEvMsgData pcMsg2_10[2] = {
    { 0x1, 0, "Hey can you check out my English\0accent?\0" },
    { 0, 0, "Dis is a pain. How's that sound? OK?\0\0" },
};

ccEvMsgData pcMsg2_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg2_01[1] = {
    { 0, 0, "You're a newbie right? I can tell\0by the way you move.\0" },
};

ccEvMsgData pcMsg2_11[2] = {
    { 0x1, 0, "Hey, do you watch a lot of anime? I\0only watch it once in a while.\0" },
    { 0, 0, "Did you watch \"Supernova\" this\0week? It's awesome! Is Kaneto\0Shiozame the captain's voice?" },
};

ccEvMsgData pcMsg2_21[1] = {
    { 0, 0, "I'm gonna learn more English since\0I'm gonna be talking to foreigners\0online." },
};

ccEvMsgData pcMsg2_02[1] = {
    { 0, 0, "You're a newbie right? I can tell\0by the way you move.\0" },
};

ccEvMsgData pcMsg2_12[2] = {
    { 0x1, 0, "Hey, do you watch a lot of anime? I\0only watch it once in a while.\0" },
    { 0, 0, "Did you watch \"Magical Miss Nova\"?\0I just love how she says, \"Bippity\0bop\" when she casts spells." },
};

ccEvMsgData pcMsg2_22[2] = {
    { 0x1, 0, "My English is getting better.\0Listen!\0" },
    { 0, 0, "Am I a flower? Yes. I am. See?\0Perfect.\0" },
};

ccEvMsgData pcMsg2_03[1] = {
    { 0, 0, "Remember the latest server crash?\0Just don't hit the reset button and\0stay calm." },
};

ccEvMsgData pcMsg2_13[2] = {
    { 0x1, 0, "Hey, do you watch a lot of anime? I\0only watch it once in a while.\0" },
    { 0, 0, "I was watching \"Novamon\" when the\0server crashed, so I was OK.\0\0" },
};

ccEvMsgData pcMsg2_23[1] = {
    { 0, 0, "I think it's better if I study\0abroad.\0" },
};

ccEvMsgData pcMsg2_04[1] = {
    { 0, 0, "Hey, you look kinda pale... just\0kidding, it's the game. =)\0" },
};

ccEvMsgData pcMsg2_14[2] = {
    { 1, 0, "The baseball game went into extra\0innings, so I missed \"Space Ship\0Super Nova.\"\0" },
    { 0, 0, "Oh well. Hachiro had a HR, so I\0guess it's OK.\0\0" },
};

ccEvMsgData pcMsg2_24[2] = {
    { 1, 0, "I'm trying to learn English, so I\0was watching some sitcoms, but I\0don't get what's so funny." },
    { 0, 0, "Is it a cultural thing?\0\0" },
};

ccEvMsgData pcMsg2_05[1] = {
    { 0, 0, "It's been getting crazy lately.\0Maybe it's time for you to quit too.\0" },
};

ccEvMsgData pcMsg2_15[2] = {
    { 1, 0, "Hey, isn't the new animation, \"New\0Generation Novangelion\" great?!\0" },
    { 0, 0, "I love Japanese animation!\0\0" },
};

ccEvMsgData pcMsg2_25[2] = {
    { 1, 0, "I'm starting to understand sitcoms\0now, but...\0\0" },
    { 0, 0, "I still don't understand the light\0bulbs!\0" },
};

ccEvMsgData pcMsg2_06[1] = {
    { 0, 0, "Did you hear? Apparently hackers\0caused the recent problems.\0" },
};

ccEvMsgData pcMsg2_16[2] = {
    { 1, 0, "Have you heard?\0\0" },
    { 0, 0, "Shiosame, who does the voice of the\0captain in \"Space Ship Super Nova,\"\0passed away." },
};

ccEvMsgData pcMsg2_26[2] = {
    { 1, 0, "I yelled, \"I am a Hacker!\" the other\0day to test my English, and they\0almost took my account." },
    { 0, 0, "I just used it because people were\0talking about it. What does it mean\0in the first place?" },
};

ccEvMsgData pcMsg2_07[2] = {
    { 0x1, 0, "Hmm? You sure look fresh. Did\0something good happen?\0" },
    { 0, 0, "Yeah right... It's the game... =)\0\0" },
};

ccEvMsgData pcMsg2_17[2] = {
    { 0x1, 0, "They're analyzing Mr. Shiosame's\0voice data for \"Space Ship Super\0Nova.\"" },
    { 0, 0, "Mr. Shiosame is the only guy who\0can be the voice of the captain, so\0it's totally cool." },
};

ccEvMsgData pcMsg2_27[2] = {
    { 0x1, 0, "I got a friend in the United\0States! I hope my English gets\0better now!" },
    { 0, 0, "Well, we only talk about anime.\0We're just a bunch of otakus. ;-)\0" },
};

ccEvMsgData* pcMsg2[48] = {
    pcMsg2_00, pcMsg2_10, pcMsg2_20, pcMsg2_01, pcMsg2_11, pcMsg2_21, pcMsg2_02, pcMsg2_12, pcMsg2_22, pcMsg2_03, pcMsg2_13, pcMsg2_23,
    pcMsg2_04, pcMsg2_14, pcMsg2_24, pcMsg2_05, pcMsg2_15, pcMsg2_25, pcMsg2_06, pcMsg2_16, pcMsg2_26, pcMsg2_07, pcMsg2_17, pcMsg2_27,
    pcMsg2_01, pcMsg2_01, pcMsg2_01, pcMsg2_01, pcMsg2_01, pcMsg2_01, pcMsg2_01, pcMsg2_01, pcMsg2_01, pcMsg2_01, pcMsg2_01, pcMsg2_01,
    pcMsg2_01, pcMsg2_01, pcMsg2_01, pcMsg2_01, pcMsg2_01, pcMsg2_01, pcMsg2_01, pcMsg2_01, pcMsg2_01, pcMsg2_01, pcMsg2_01, pcMsg2_01,
};

ccEvMsgData pcMsg3_00[1] = {
    { 0x100, 0, "Wish I could get good items...\0\0" },
};

ccEvMsgData pcMsg3_10[1] = {
    { 0, 0, "When you hear about unfortunate\0incidents, doesn't it make you feel\0you're lucky to be here?" },
};

ccEvMsgData pcMsg3_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg3_01[1] = {
    { 0, 0, "I never have any luck.... Seems to\0be the same with areas...\0" },
};

ccEvMsgData pcMsg3_11[1] = {
    { 0,
      0,
      "Something eerie happened to me today.\0"
      "50 black cats appeared before me and\0just stared at me. What do you think?" },
};

ccEvMsgData pcMsg3_21[2] = {
    { 0x1, 0, "...? Hey! There's something on your\0shoulder!\0" },
    { 0, 0, "What? No, I haven't seen any kind\0of powerful warrior ghosts!\0" },
};

ccEvMsgData pcMsg3_02[2] = {
    { 0x1, 0, "The only rare item that I have...\0\0" },
    { 0, 0, "I got it from Orca... Wonder what\0he's doing these days...\0" },
};

ccEvMsgData pcMsg3_12[2] = {
    { 0x1, 0, "I think I'm one of those girls that\0are forever cursed or something...\0you know?" },
    { 0, 0, "Yeah, that's it. I wonder what's\0gonna happen next?\0" },
};

ccEvMsgData pcMsg3_22[2] = {
    { 0x1, 0, "You know what? Just between you and\0me... I see... ghosts...\0" },
    { 0, 0, "There's a girl with a white face\0behind you!!!\0\0" },
};

ccEvMsgData pcMsg3_03[1] = {
    { 0, 0, "I lost the rare item when the\0server crashed... How unlucky can I\0get..." },
};

ccEvMsgData pcMsg3_13[1] = {
    { 0, 0, "I hope the server didn't crash\0because of my bad luck?! Hey, why\0are you looking away!?" },
};

ccEvMsgData pcMsg3_23[2] = {
    { 1, 0, "Just between you and me... I see...\0ghosts...\0" },
    { 0, 0, "Like, I see a stone figure behind\0you. Hmmm... What does it all mean?\0" },
};

ccEvMsgData pcMsg3_04[1] = {
    { 0, 0, "Maybe I'll find some new stuff in\0\x83\xA9 server... Huh, yeah right...\0" },
};

ccEvMsgData pcMsg3_14[2] = {
    { 1, 0, "All the dishes in my house are\0plastic.\0" },
    { 0, 0, "I'd break all of them if they were\0glass. It's just one of those\0\"feelings\"... you know?" },
};

ccEvMsgData pcMsg3_24[2] = {
    { 1, 0, "The city lights of Carmina Gadelica\0are very beautiful. They are like\0jewels in the sky." },
    { 0, 0, "They are too bright for me.\0\0" },
};

ccEvMsgData pcMsg3_05[1] = {
    { 0, 0, "They call me \"Lady Luckless.\" But\0I've only been lucky at... getting\0food poisoning..." },
};

ccEvMsgData pcMsg3_15[2] = {
    { 1, 0, "There are no strings on any of my\0shoes.\0" },
    { 0, 0, "The shoe strings keep breaking on\0me for some reason.\0" },
};

ccEvMsgData pcMsg3_25[2] = {
    { 1, 0, "I met someone for the first time\0and we ended up playing together\0until early in the morning." },
    { 0, 0, "But everyone tells me that the\0server was down that day, so I\0couldn't have played." },
};

ccEvMsgData pcMsg3_06[1] = {
    { 0, 0, "Viruses are scary...\0\0" },
};

ccEvMsgData pcMsg3_16[2] = {
    { 1, 0, "I get about 10 mails each day, and\0at least 4 of them have some\0attachment on it." },
    { 0, 0, "So I should be well prepared.\0\0\0" },
};

ccEvMsgData pcMsg3_26[2] = {
    { 1, 0, "This is just between you and me,\0but I fell asleep the other day\0when I was playing." },
    { 0, 0, "I woke up and apologized, but my\0friends said, \"What? You were\0playing just fine!\" Creepy..." },
};

ccEvMsgData pcMsg3_07[2] = {
    { 0x1, 0, "Look at this!! Even with my\0horrible luck I got a rare item!\0" },
    { 0, 0, "They can't call me \"Lady\0Luckless\" anymore!!\0" },
};

ccEvMsgData pcMsg3_17[2] = {
    { 0x1, 0, "Oh, I used to only get spam, but\0I'm starting to get prize mails\0as well!" },
    { 0, 0, "I got a new PC for just $200!\0\0\0" },
};

ccEvMsgData pcMsg3_27[2] = {
    { 0x1, 0, "Oh, I got a friend the other day.\0It's the girl in the red skirt\0that's always looking at me." },
    { 0, 0, "What? A ghost? There are no such\0things as ghosts! Oh, wait. I'm on\0the third floor... Huh?" },
};

ccEvMsgData* pcMsg3[48] = {
    pcMsg3_00, pcMsg3_10, pcMsg3_20, pcMsg3_01, pcMsg3_11, pcMsg3_21, pcMsg3_02, pcMsg3_12, pcMsg3_22, pcMsg3_03, pcMsg3_13, pcMsg3_23,
    pcMsg3_04, pcMsg3_14, pcMsg3_24, pcMsg3_05, pcMsg3_15, pcMsg3_25, pcMsg3_06, pcMsg3_16, pcMsg3_26, pcMsg3_07, pcMsg3_17, pcMsg3_27,
    pcMsg3_01, pcMsg3_01, pcMsg3_01, pcMsg3_01, pcMsg3_01, pcMsg3_01, pcMsg3_01, pcMsg3_01, pcMsg3_01, pcMsg3_01, pcMsg3_01, pcMsg3_01,
    pcMsg3_01, pcMsg3_01, pcMsg3_01, pcMsg3_01, pcMsg3_01, pcMsg3_01, pcMsg3_01, pcMsg3_01, pcMsg3_01, pcMsg3_01, pcMsg3_01, pcMsg3_01,
};

ccEvMsgData pcMsg4_00[1] = {
    { 0x100, 0, "Yo yo! Are ya havin' fun?\0\0" },
};

ccEvMsgData pcMsg4_10[1] = {
    { 0, 0, "Hey! You're not the sorceress! I\0was fooled by your red color.\0Sorry, but I'll be on my way now." },
};

ccEvMsgData pcMsg4_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg4_01[1] = {
    { 0, 0, "This game is soooo awesome!! What?\0No, I'm not one of the\0programmers. =)" },
};

ccEvMsgData pcMsg4_11[1] = {
    { 0, 0, "This game rocks! The story and\0design is the bomb!\0" },
};

ccEvMsgData pcMsg4_21[1] = {
    { 0, 0, "Say hi to Piros for me.\0\0" },
};

ccEvMsgData pcMsg4_02[1] = {
    { 0, 0, "The random area selector is totally\0awesome! It's such a thrill!\0" },
};

ccEvMsgData pcMsg4_12[2] = {
    { 0x1, 0, "I went on a journey with this girl\0last time and it felt so real, man.\0" },
    { 0, 0, "It's like destiny that we met.\0\0" },
};

ccEvMsgData pcMsg4_22[2] = {
    { 0x1, 0, "I got this weird rash last week. I\0went to the doctor's and it was an\0insect bite." },
    { 0, 0, "Careful where you go, man.\0\0" },
};

ccEvMsgData pcMsg4_03[1] = {
    { 0, 0, "The server crashed? Don't matter to\0me. That's just fine!!\0" },
};

ccEvMsgData pcMsg4_13[1] = {
    { 0, 0, "It's exciting because of the fact\0that the server crashes. Don't you\0get it, man?!" },
};

ccEvMsgData pcMsg4_23[1] = {
    { 0, 0, "I'm so screwed. My homework's\0piling up but I'd rather play \"The\0World\"..." },
};

ccEvMsgData pcMsg4_04[1] = {
    { 0, 0, "Whoohoo! \x83\xA9 server is open! Things\0are going to get interesting!\0" },
};

ccEvMsgData pcMsg4_14[2] = {
    { 1, 0, "You seem to be playing a lot with\0girls, but this is an online game,\0so they may not actually be girls." },
    { 0, 0, "I'm not bragging or anything, but\0the girl that I play with is a\0priestess in real life!" },
};

ccEvMsgData pcMsg4_24[1] = {
    { 0, 0, "I get so anxious when I'm in\0Carmina Gadelica! Hey, I don't have\0ulterior motives or anything." },
};

ccEvMsgData pcMsg4_05[1] = {
    { 0, 0, "Yeah, sounds like things are bad.\0But hey, it's part of the fun!\0" },
};

ccEvMsgData pcMsg4_15[1] = {
    { 0, 0, "Even if the world ends, I can live\0on as long as the priestess is\0still around!\0" },
};

ccEvMsgData pcMsg4_25[2] = {
    { 1, 0, "They terminated my account for some\0reason!\0" },
    { 0, 0, "I did set up a dummy account in\0case these things happened, but I\0can't believe this!" },
};

ccEvMsgData pcMsg4_06[1] = {
    { 0, 0, "Virus? Hackers? Who cares?! Just\0makes it more interesting!!\0" },
};

ccEvMsgData pcMsg4_16[1] = {
    { 0, 0, "If the hacker was a priestess, I'd\0forgive her! Wouldn't a hacker\0priestess be great?!" },
};

ccEvMsgData pcMsg4_26[1] = {
    { 0, 0, "This isn't a bug! It's just pretty\0patterns!\0" },
};

ccEvMsgData pcMsg4_07[1] = {
    { 0, 0, "The more people that play, the more\0fun this game gets.\0" },
};

ccEvMsgData pcMsg4_17[2] = {
    { 1, 0, "I met the girl who's a priestess in\0real life.\0\0" },
    { 0, 0, "I'm sorry, I was wrong!\0\0" },
};

ccEvMsgData pcMsg4_27[1] = {
    { 0, 0, "Don't talk to me in some archaic\0speech! It gets on my nerves!\0\0" },
};

ccEvMsgData* pcMsg4[48] = {
    pcMsg4_00, pcMsg4_10, pcMsg4_20, pcMsg4_01, pcMsg4_11, pcMsg4_21, pcMsg4_02, pcMsg4_12, pcMsg4_22, pcMsg4_03, pcMsg4_13, pcMsg4_23,
    pcMsg4_04, pcMsg4_14, pcMsg4_24, pcMsg4_05, pcMsg4_15, pcMsg4_25, pcMsg4_06, pcMsg4_16, pcMsg4_26, pcMsg4_07, pcMsg4_17, pcMsg4_27,
    pcMsg4_01, pcMsg4_01, pcMsg4_01, pcMsg4_01, pcMsg4_01, pcMsg4_01, pcMsg4_01, pcMsg4_01, pcMsg4_01, pcMsg4_01, pcMsg4_01, pcMsg4_01,
    pcMsg4_01, pcMsg4_01, pcMsg4_01, pcMsg4_01, pcMsg4_01, pcMsg4_01, pcMsg4_01, pcMsg4_01, pcMsg4_01, pcMsg4_01, pcMsg4_01, pcMsg4_01,
};

ccEvMsgData pcMsg5_00[1] = {
    { 0x100, 0, "......\0\0" },
};

ccEvMsgData pcMsg5_10[1] = {
    { 0, 0, "Uh....it's......star...ting to\0...slow...down ag....ain....\0T...alk...to....you...la....ter." },
};

ccEvMsgData pcMsg5_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg5_01[3] = {
    { 0x1, 0, ".........\0\0" },
    { 0x1, 0, ".........\0\0" },
    { 0, 0, "... Sorry... slow connection...\0\0" },
};

ccEvMsgData pcMsg5_11[3] = {
    { 0x1, 0, ".........\0\0" },
    { 0x1, 0, ".........\0\0" },
    { 0, 0, "Hey, this is supposed to be\0broadband...\0" },
};

ccEvMsgData pcMsg5_21[3] = {
    { 0x1, 0, ".........\0\0" },
    { 0x1, 0, ".........\0\0" },
    { 0, 0, "Can... I help... you? Sorry... it's\0about... to... crash... again...\0" },
};

ccEvMsgData pcMsg5_02[3] = {
    { 0x1, 0, ".........\0\0" },
    { 0x1, 0, ".........\0\0" },
    { 0, 0, "...My connection... is so slow...\0...Don't... talk to me... ...too...\0much..." },
};

ccEvMsgData pcMsg5_12[3] = {
    { 0x1, 0, ".........\0\0" },
    { 0x1, 0, ".........\0\0" },
    { 0, 0, "Um... wait... Can... you see... me?\0This is... so... slow...\0" },
};

ccEvMsgData pcMsg5_22[3] = {
    { 0x1, 0, ".........\0\0" },
    { 0x1, 0, ".........\0\0" },
    { 0, 0, "What... does... PING... 3000 mean?\0\0" },
};

ccEvMsgData pcMsg5_03[3] = {
    { 0x1, 0, ".........\0\0" },
    { 0x1, 0, ".........\0\0" },
    { 0, 0, "...the server crashed? Happens to\0me... every day...\0...hahahahaha... =(" },
};

ccEvMsgData pcMsg5_13[3] = {
    { 0x1, 0, ".........\0\0" },
    { 0x1, 0, ".........\0\0" },
    { 0, 0, "Uh... sorry... It froze.... so I\0had... to... reboot...\0" },
};

ccEvMsgData pcMsg5_23[3] = {
    { 0x1, 0, ".........\0\0" },
    { 0x1, 0, ".........\0\0" },
    { 0, 0, "Do I... look... like I'm...\0walking... normally? It looks\0like... I'm... warping..." },
};

ccEvMsgData pcMsg5_04[3] = {
    { 0x1, 0, ".........\0\0" },
    { 0x1, 0, ".........\0\0" },
    { 0, 0, "...\x83\xA9 server... is open... ...took\0me... 20 mins... ...to get that...\0mail..." },
};

ccEvMsgData pcMsg5_14[3] = {
    { 0x1, 0, ".........\0\0" },
    { 0x1, 0, ".........\0\0" },
    { 0, 0, "...For some... reason, \"The...\0World\"... eats up... my memory...\0I... should call CC... Corp...\0" },
};

ccEvMsgData pcMsg5_24[3] = {
    { 0x1, 0, ".........\0\0" },
    { 0x1, 0, ".........\0\0" },
    { 0, 0, "There are... more people in new\0...servers... so it's... heavier...\0than... usual..." },
};

ccEvMsgData pcMsg5_05[3] = {
    { 1, 0, ".........\0\0" },
    { 1, 0, ".........\0\0" },
    { 0, 0, "...kind of... crazy...\0\0" },
};

ccEvMsgData pcMsg5_15[3] = {
    { 1, 0, ".........\0\0" },
    { 1, 0, ".........\0\0" },
    { 0, 0, "CC Corp.'s customer... service...\0...said... they... don't... know...\0.........." },
};

ccEvMsgData pcMsg5_25[3] = {
    { 1, 0, ".........\0\0" },
    { 1, 0, ".........\0\0" },
    { 0, 0, "...It freezes... every... time... I\0fight... monsters... so my level\0...won't go any... higher..." },
};

ccEvMsgData pcMsg5_06[2] = {
    { 1, 0, ".........\0\0" },
    { 0, 0, "...hackers are... pretty scary...\0\0" },
};

ccEvMsgData pcMsg5_16[2] = {
    { 1, 0, ".........\0\0" },
    { 0, 0, "I... think... I'll get... dis...\0connected before it... finishes...\0...downloading... the virus..." },
};

ccEvMsgData pcMsg5_26[2] = {
    { 1, 0, ".........\0\0" },
    { 0, 0, "...I bet... hackers... have great\0connections...\0" },
};

ccEvMsgData pcMsg5_07[1] = {
    { 0, 0, "I can't believe how great it feels\0to talk at this speed! I'm free at\0last!!" },
};

ccEvMsgData pcMsg5_17[1] = {
    { 0, 0, "I think I'm getting out of shape\0because I just keep playing games\0all day..." },
};

ccEvMsgData pcMsg5_27[2] = {
    { 1, 0, "...........................\0\0" },
    { 0, 0, "...Oh, it's fixed. It slows down\0sometimes, but it's much much\0better than before!" },
};

ccEvMsgData* pcMsg5[48] = {
    pcMsg5_00, pcMsg5_10, pcMsg5_20, pcMsg5_01, pcMsg5_11, pcMsg5_21, pcMsg5_02, pcMsg5_12, pcMsg5_22, pcMsg5_03, pcMsg5_13, pcMsg5_23,
    pcMsg5_04, pcMsg5_14, pcMsg5_24, pcMsg5_05, pcMsg5_15, pcMsg5_25, pcMsg5_06, pcMsg5_16, pcMsg5_26, pcMsg5_07, pcMsg5_17, pcMsg5_27,
    pcMsg5_01, pcMsg5_01, pcMsg5_01, pcMsg5_01, pcMsg5_01, pcMsg5_01, pcMsg5_01, pcMsg5_01, pcMsg5_01, pcMsg5_01, pcMsg5_01, pcMsg5_01,
    pcMsg5_01, pcMsg5_01, pcMsg5_01, pcMsg5_01, pcMsg5_01, pcMsg5_01, pcMsg5_01, pcMsg5_01, pcMsg5_01, pcMsg5_01, pcMsg5_01, pcMsg5_01,
};

ccEvMsgData pcMsg6_00[1] = {
    { 0x100, 0, "Morning! What's up?\0\0" },
};

ccEvMsgData pcMsg6_10[1] = {
    { 0, 0, "Hey! I just got an email from\0Ushiwaka. Gotta go.\0" },
};

ccEvMsgData pcMsg6_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg6_01[1] = {
    { 0, 0, "Heavy Axemen are so slow! I should\0have been a Twin Blade.\0" },
};

ccEvMsgData pcMsg6_11[1] = {
    { 0, 0, "Come to think of it, Benkei used a\0spear, not an ax... I'm gonna redo\0my character." },
};

ccEvMsgData pcMsg6_21[1] = {
    { 0, 0, "Are you gonna give me that item?\0I'm Benkei; you know I collect\0weapons, right?\0" },
};

ccEvMsgData pcMsg6_02[1] = {
    { 0, 0, "Heavy Axemen are so slow! I should\0have been a Twin Blade.\0" },
};

ccEvMsgData pcMsg6_12[1] = {
    { 0, 0, "I have a friend named Ushiwaka and\0He is just SO cool. Wish I could be\0like him." },
};

ccEvMsgData pcMsg6_22[1] = {
    { 0, 0, "Lots of people give me items, but\0they're all useless.\0" },
};

ccEvMsgData pcMsg6_03[2] = {
    { 0x1, 0, "Attacks are useless against ghosts.\0\0" },
    { 0, 0, "I should've got some magic...\0\0\0" },
};

ccEvMsgData pcMsg6_13[1] = {
    { 0, 0, "When I talked to Hayate, he said\0that the Heavy Axeman's cool. Yeah,\0he's got power, but..." },
};

ccEvMsgData pcMsg6_23[1] = {
    { 0, 0, "I got a great one from a treasure\0box, but I had to leave it in\0storage 'cuz I couldn't carry" },
};

ccEvMsgData pcMsg6_04[2] = {
    { 0x1, 0, "High \"Body\" tolerance can't\0defend against sleep and charm...\0" },
    { 0, 0, "Just wish my \"Spirit\" tolerance\0will go up...\0" },
};

ccEvMsgData pcMsg6_14[2] = {
    { 0x1, 0, "Although I'm a game character, I've\0got a weak point like the real\0Benkei." },
    { 0, 0, "I think I might have flunked my\0midterms.\0" },
};

ccEvMsgData pcMsg6_24[2] = {
    { 0x1, 0, "I'm collecting weapons like the\0real weapons, but the real guy\0collected his enemy's weapons." },
    { 0, 0, "But I can't PK in this version of\0\"The World,\" so... oh, well.\0\0" },
};

ccEvMsgData pcMsg6_05[2] = {
    { 0x1, 0, "I got all \"Fire\" Element armor...\0\0" },
    { 0, 0, "...but it was useless against the\0Dalaigon... maybe I'll increase\0\"Water\" Element this time..." },
};

ccEvMsgData pcMsg6_15[2] = {
    { 0x1, 0, "I didn't flunk my midterms! I was\0pretty close though. :-)\0" },
    { 0, 0, "If I flunked it, my mom would've\0taken the game away from me, but\0now I can play freely!" },
};

ccEvMsgData pcMsg6_25[2] = {
    { 0x1, 0, "I've got a pretty good collection\0of weapons now. I wonder how much\0money I could make..." },
    { 0, 0, "Oh! I shouldn't be having these\0thoughts!\0" },
};

ccEvMsgData pcMsg6_06[2] = {
    { 0x1, 0, "I got all the attack skills, but\0couldn't heal anyone, so we quit.\0" },
    { 0, 0, "You really need to be able to heal.\0\0" },
};

ccEvMsgData pcMsg6_16[2] = {
    { 0x1, 0, "Ushiwaka is late though... I'm\0waiting for him to show up, but he\0hasn't come home yet." },
    { 0, 0, "Is he scared off by this? He'll\0never be my rival if he gets scared\0of something like this!" },
};

ccEvMsgData pcMsg6_26[2] = {
    { 0x1, 0, "People have been giving me good\0weapons since the city got\0messed up." },
    { 0, 0, "There's a weird rumor going around\0as well. I wonder if people are\0going to quit? Oh well." },
};

ccEvMsgData pcMsg6_07[1] = {
    { 0, 0, "Heavy Axemen are slow, but they\0sure are dependable.\0" },
};

ccEvMsgData pcMsg6_17[1] = {
    { 0, 0, "Benkei has the strength and\0Ushiwaka has the skills! We're as\0good as your Azure guys!" },
};

ccEvMsgData pcMsg6_27[1] = {
    { 0, 0, "Oh, and I got 100 weapons, but now\0all my items are filled up. What\0should I do?" },
};

ccEvMsgData* pcMsg6[48] = {
    pcMsg6_00, pcMsg6_10, pcMsg6_20, pcMsg6_01, pcMsg6_11, pcMsg6_21, pcMsg6_02, pcMsg6_12, pcMsg6_22, pcMsg6_03, pcMsg6_13, pcMsg6_23,
    pcMsg6_04, pcMsg6_14, pcMsg6_24, pcMsg6_05, pcMsg6_15, pcMsg6_25, pcMsg6_06, pcMsg6_16, pcMsg6_26, pcMsg6_07, pcMsg6_17, pcMsg6_27,
    pcMsg6_01, pcMsg6_01, pcMsg6_01, pcMsg6_01, pcMsg6_01, pcMsg6_01, pcMsg6_01, pcMsg6_01, pcMsg6_01, pcMsg6_01, pcMsg6_01, pcMsg6_01,
    pcMsg6_01, pcMsg6_01, pcMsg6_01, pcMsg6_01, pcMsg6_01, pcMsg6_01, pcMsg6_01, pcMsg6_01, pcMsg6_01, pcMsg6_01, pcMsg6_01, pcMsg6_01,
};

ccEvMsgData pcMsg7_00[1] = {
    { 0x100, 0, "Good evening. How are you?\0\0" },
};

ccEvMsgData pcMsg7_10[1] = {
    { 0, 0, "What? Do I hear a cry for help?! The\0beautiful Twin Blade Hayate is on\0her way. Just you wait!" },
};

ccEvMsgData pcMsg7_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg7_01[1] = {
    { 0, 0, "Aren't Twin Blades weak? I should\0have picked Heavy Blade.\0" },
};

ccEvMsgData pcMsg7_11[2] = {
    { 0x1, 0, "Roaring Twin Blade... Hayate Beam!\0Now you must deal with me, the\0beautiful warrior princess, Hayate!" },
    { 0, 0, "Oh! How long have you been\0standing there?!\0" },
};

ccEvMsgData pcMsg7_21[2] = {
    { 0x1, 0, "Hey wait a sec! I've never seen\0that weapon before!\0" },
    { 0, 0, "Oh... wait. I have it... don't you\0wish you had something more\0powerful?" },
};

ccEvMsgData pcMsg7_02[1] = {
    { 0, 0, "Aren't Twin Blades weak? Should\0have picked a Heavy Blade.\0" },
};

ccEvMsgData pcMsg7_12[2] = {
    { 0x1, 0, "I wanna make an impact when I make\0an appearance...\0" },
    { 0, 0, "But I gotta level up before I try\0anything stupid... Otherwise, it'll\0be embarrassing." },
};

ccEvMsgData pcMsg7_22[2] = {
    { 0x1, 0, "Hey wait a sec! I've never seen\0that weapon before!\0" },
    { 0, 0, "Where did you get it? I want one\0too. Hahaha.\0" },
};

ccEvMsgData pcMsg7_03[2] = {
    { 0x1, 0, "Magic skills never work too well on\0Golems...\0" },
    { 0, 0, "I should've beefed up on attack\0skills.\0" },
};

ccEvMsgData pcMsg7_13[1] = {
    { 0, 0, "When I was talking to Benkei, we\0were both envious of each other's\0job class...\0" },
};

ccEvMsgData pcMsg7_23[2] = {
    { 0x1, 0, "Hey! Did you get a new weapon?\0\0" },
    { 0, 0, "How did you get so many weapons in\0such a short time?!\0" },
};

ccEvMsgData pcMsg7_04[2] = {
    { 0x1, 0, "Even with high spirit tolerance,\0I'm still wide open to poison and\0paralysis." },
    { 0, 0, "Argh! What should I do to increase\0body tolerance?\0" },
};

ccEvMsgData pcMsg7_14[2] = {
    { 0x1, 0, "If you've got any problems, please\0tell me and the Beautiful Warrior\0Hayate will fix it!" },
    { 0, 0, "Oh, but you seem stronger than me.\0I'll count on you when I'm in\0trouble." },
};

ccEvMsgData pcMsg7_24[1] = {
    { 0, 0, "What's the most powerful Twin Blade\0weapon in \x83\xA9 Server? I'll get it\0first this time!" },
};

ccEvMsgData pcMsg7_05[2] = {
    { 0x1, 0, "Damn!! Attacks with skills from\0\"Water\" Element armors were\0useless..." },
    { 0, 0, "...against the Hydrosaurus! I'm\0going back with \"Fire\" Element\0for revenge." },
};

ccEvMsgData pcMsg7_15[2] = {
    { 0x1, 0, "I tried to help some people the\0other day like a good hero should.\0" },
    { 0, 0, "But the monsters were much more\0powerful than I thought, so I died!\0I need to get stronger!" },
};

ccEvMsgData pcMsg7_25[1] = {
    { 0, 0, "What? Where did you get that\0weapon?! I open every single chest\0I find, but I've never seen it!\0" },
};

ccEvMsgData pcMsg7_06[2] = {
    { 0x1, 0, "I had plenty of healing skills, but\0they ganged up on us and it was\0GAME OVER..." },
    { 0, 0, "Just goes to show, you need some\0kind of attack skills that kick\0some major butt." },
};

ccEvMsgData pcMsg7_16[1] = {
    { 0, 0, "Roaring Twin Blade, Hayate Justice!\0Beautiful Warrior Hayate!\0" },
};

ccEvMsgData pcMsg7_26[2] = {
    { 0x1, 0, "Wait one minute! I've never seen\0that weapon before!\0" },
    { 0, 0, "You've got a lot of different\0weapons! I'm amazed. Give me\0anything you don't need! ;)" },
};

ccEvMsgData pcMsg7_07[1] = {
    { 0, 0, "Twin Blades are weak, but they got\0speed!\0" },
};

ccEvMsgData pcMsg7_17[2] = {
    { 1, 0, "I'm getting better at being a hero!\0Beautiful Warrior Hayate!\0" },
    { 0, 0, "Hmm... maybe I should form a team\0now. I'll be the Red Ranger!\0\0" },
};

ccEvMsgData pcMsg7_27[2] = {
    { 1, 0, "Hey, isn't that one of the most\0powerful Twin Blade weapon? You\0truly are amazing!" },
    { 0, 0, "Oh, I'm sorry! I shouldn't talk to\0you like that.\0" },
};

ccEvMsgData* pcMsg7[48] = {
    pcMsg7_00, pcMsg7_10, pcMsg7_20, pcMsg7_01, pcMsg7_11, pcMsg7_21, pcMsg7_02, pcMsg7_12, pcMsg7_22, pcMsg7_03, pcMsg7_13, pcMsg7_23,
    pcMsg7_04, pcMsg7_14, pcMsg7_24, pcMsg7_05, pcMsg7_15, pcMsg7_25, pcMsg7_06, pcMsg7_16, pcMsg7_26, pcMsg7_07, pcMsg7_17, pcMsg7_27,
    pcMsg7_01, pcMsg7_01, pcMsg7_01, pcMsg7_01, pcMsg7_01, pcMsg7_01, pcMsg7_01, pcMsg7_01, pcMsg7_01, pcMsg7_01, pcMsg7_01, pcMsg7_01,
    pcMsg7_01, pcMsg7_01, pcMsg7_01, pcMsg7_01, pcMsg7_01, pcMsg7_01, pcMsg7_01, pcMsg7_01, pcMsg7_01, pcMsg7_01, pcMsg7_01, pcMsg7_01,
};

ccEvMsgData pcMsg8_00[1] = {
    { 0x100, 0, "Wassup!\0\0" },
};

ccEvMsgData pcMsg8_10[1] = {
    { 0, 0, "You like gossip, don'cha? Well,\0just hold on 'cuz I'm gonna get\0some really juicy info in a bit." },
};

ccEvMsgData pcMsg8_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg8_01[2] = {
    { 0x1, 0, "Ain't it different with W3 at full\0blast? I thought even the patch\0wouldn't fix it." },
    { 0, 0, "CC does a pretty good job though.\0\0" },
};

ccEvMsgData pcMsg8_11[1] = {
    { 0, 0, "That's so intense! For me, that's\0like a 100 HIT combo.\0" },
};

ccEvMsgData pcMsg8_21[1] = {
    { 0, 0, "I dunno about the next prez. Seems\0like he knows what's up, but I\0doubt he can fix the GDO prob." },
};

ccEvMsgData pcMsg8_02[2] = {
    { 0x1, 0, "The \x83\xB0 guy who was against the two,\0Azure Sky and Sea...\0" },
    { 0, 0, "I heard he be all worked up. Well\0it's just a rumor.\0" },
};

ccEvMsgData pcMsg8_12[2] = {
    { 0x1, 0, "Did you read Game Weekly? That\0sucks! That's why I hate the BQ Gen.\0" },
    { 0, 0, "That's what happens when you keep\0shooting beams at people.\0" },
};

ccEvMsgData pcMsg8_22[1] = {
    { 0, 0, "The head of Jyoto Elec. was mugged\0again. Well, what retard carries\0around $1 million in his wallet?!" },
};

ccEvMsgData pcMsg8_03[1] = {
    { 0, 0, "That thing from before... I heard a\0couple of guys on the maintenance\0crew got popped." },
};

ccEvMsgData pcMsg8_13[1] = {
    { 0, 0, "So what else is going on? Are you\0starting to rake in the dough?!\0Yeah, I bet you are." },
};

ccEvMsgData pcMsg8_23[1] = {
    { 0, 0, "Madame Cobalt doesn't look 95 at\0all! I guess all that surgery paid\0off..." },
};

ccEvMsgData pcMsg8_04[2] = {
    { 0x1, 0, "If \x83\xA9 is open, that must mean they\0tightened up on the NEL. Hey, it\0goes on sale in 2 months." },
    { 0, 0, "No matter how well you know PA,\0they wouldn't start early with a J\0only, would they?" },
};

ccEvMsgData pcMsg8_14[2] = {
    { 0x1, 0, "I went to Comiket the other day.\0\"Studio Red Frog\" had a huge line\0in front of it and they sold out!" },
    { 0, 0, "I mean 10k copies were sold out in\0one hour! I got a copy, and it's\0great!" },
};

ccEvMsgData pcMsg8_24[2] = {
    { 0x1, 0, "It's going to be on this month's\0\"Flesh!\" but Kaki and Sawa are\0going out!" },
    { 0, 0, "I'm totally depressed! I don't\0think I'm going to get over it.\0\0" },
};

ccEvMsgData pcMsg8_05[2] = {
    { 0x1, 0, "There's like, some spooky folks\0behind CC Corp., but aren't more\0than half with W anyway?" },
    { 0, 0, "They don't mix very good with\0'white badges.' I bet 2 or 3 got\0the hook..." },
};

ccEvMsgData pcMsg8_15[2] = {
    { 0x1, 0, "The magazine I got the other day\0was great! It's already going for\0$500 in an online auction!" },
    { 0, 0, "I guess everyone is just in love\0with it. Really.\0" },
};

ccEvMsgData pcMsg8_25[2] = {
    { 0x1, 0, "The novel \"Bonds of Blood\" has sold\0over 5 million copies, and George\0Stevens is going to make a film!" },
    { 0, 0, "The guy was an unknown author. It\0really is the American dream.\0" },
};

ccEvMsgData pcMsg8_06[2] = {
    { 0x1, 0, "Security must be crying their eyes\0out, what with PD and Ice wiped\0out..." },
    { 0, 0, "I bet they reminisce about the days\0of firewalls...\0" },
};

ccEvMsgData pcMsg8_16[1] = {
    { 0, 0, "In order to get Shira in \"Twinkle\0Diary,\" you got to samba at the\0school at 5 PM and clear it!" },
};

ccEvMsgData pcMsg8_26[1] = {
    { 0, 0, "Appelly surgically moved her mole\0by her lips! I'm totally into her!\0" },
};

ccEvMsgData pcMsg8_07[1] = {
    { 0, 0, "So, a fracto merger? I thought so...\0\0" },
};

ccEvMsgData pcMsg8_17[2] = {
    { 1, 0, "Did you read Game 2? I am so into\0Hijiki in \"Twinkle Diary 2\"!\0\0" },
    { 0, 0, "The Shira pillow on the auction\0site was $2000!\0" },
};

ccEvMsgData pcMsg8_27[1] = {
    { 0, 0, "The onion head on Tetsuko is\0getting so much bigger! I wonder\0why she does that." },
};

ccEvMsgData* pcMsg8[45] = {
    pcMsg8_00, pcMsg8_10, pcMsg8_20, pcMsg8_01, pcMsg8_11, pcMsg8_21, pcMsg8_02, pcMsg8_12, pcMsg8_22, pcMsg8_03, pcMsg8_13, pcMsg8_23, pcMsg8_04, pcMsg8_14, pcMsg8_24,
    pcMsg8_05, pcMsg8_15, pcMsg8_25, pcMsg8_06, pcMsg8_16, pcMsg8_26, pcMsg8_07, pcMsg8_17, pcMsg8_27, pcMsg8_01, pcMsg8_01, pcMsg8_01, pcMsg8_01, pcMsg8_01, pcMsg8_01,
    pcMsg8_01, pcMsg8_01, pcMsg8_01, pcMsg8_01, pcMsg8_01, pcMsg8_01, pcMsg8_01, pcMsg8_01, pcMsg8_01, pcMsg8_01, pcMsg8_01, pcMsg8_01, pcMsg8_01, pcMsg8_01, pcMsg8_01,
};

ccEvMsgData pcMsg9_00[1] = {
    { 0x100, 0, "How are you doing?\0\0" },
};

ccEvMsgData pcMsg9_10[1] = {
    { 0, 0, "I turn my back for a sec to chat,\0and my mailbox is full. Hold on,\0let me sort everything out." },
};

ccEvMsgData pcMsg9_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg9_01[1] = {
    { 0, 0, "I just started this game and\0finally I'm getting the hang of it.\0" },
};

ccEvMsgData pcMsg9_11[1] = {
    { 0, 0, "Hope I make a hundred friends.\0\0" },
};

ccEvMsgData pcMsg9_21[1] = {
    { 0, 0, "There are so many fights going on\0within my group. I wish we could\0all get along." },
};

ccEvMsgData pcMsg9_02[2] = {
    { 0x1, 0, "Weren't you walking with Orca the\0other day?\0" },
    { 0, 0, "That's quite impressive, to know\0such a celebrity.\0" },
};

ccEvMsgData pcMsg9_12[2] = {
    { 0x1, 0, "Um... if you know Orca, you must\0also know Balmung?\0" },
    { 0, 0, "Um... do you think you can\0introduce me to them?\0" },
};

ccEvMsgData pcMsg9_22[2] = {
    { 0x1, 0, "I think my cousin hates me. Pretty\0sad, huh?\0" },
    { 0, 0, "But I'm going to pull through this.\0I'm not giving up.\0" },
};

ccEvMsgData pcMsg9_03[1] = {
    { 0, 0, "Were you all right when the game\0crashed?\0" },
};

ccEvMsgData pcMsg9_13[1] = {
    { 0, 0, "My goal is to have 100 friends! I'm\0at 38 now, so I have 62 left to go!\0" },
};

ccEvMsgData pcMsg9_23[2] = {
    { 0x1, 0, "I found out later that the server\0crashed.  I was on the phone at the\0time, so that saved me." },
    { 0, 0, "I owe my friend one!\0\0" },
};

ccEvMsgData pcMsg9_04[1] = {
    { 0, 0, "Isn't it great that \x83\xA9 server is\0back online?\0" },
};

ccEvMsgData pcMsg9_14[2] = {
    { 1, 0, "I saw Lord Balmung the other day in\0this town! *sigh* He is just sooooo\0good looking!" },
    { 0, 0, "If I ever formed a party with him I\0think I'd faint.\0" },
};

ccEvMsgData pcMsg9_24[2] = {
    { 1, 0, "People in this world are so mean to\0each other and are very hurtful.\0" },
    { 0, 0, "I wish people would think more\0about others. Being at peace is\0the best." },
};

ccEvMsgData pcMsg9_05[1] = {
    { 0, 0, "I came, but the server's messed up\0so I don't think I'll go to any\0areas..." },
};

ccEvMsgData pcMsg9_15[1] = {
    { 0, 0, "100 Friend List! I've got 54 right\0now! I'm past the half way point!\0" },
};

ccEvMsgData pcMsg9_25[2] = {
    { 1, 0, "My friend and I went for a drive\0the other day. It was great! I love\0convertibles on a sunny day!" },
    { 0, 0, "It sucked that it rained on the way\0back though. :)\0" },
};

ccEvMsgData pcMsg9_06[1] = {
    { 0, 0, "I can't believe these hackers...\0Going around spreading viruses...\0" },
};

ccEvMsgData pcMsg9_16[2] = {
    { 1, 0, "100 Friend List! I'm up to 70 now!\0I only need 30 more for 100!\0" },
    { 0, 0, "There's a lot less players these\0days, so I don't know if I'll be\0able to make it." },
};

ccEvMsgData pcMsg9_26[2] = {
    { 1, 0, "My cousin's PC got infected with a\0virus. I thought she didn't like\0me, so it's good to talk, but..." },
    { 0, 0, "I only play \"The World\" on my PC,\0so I have no idea. What should I do?\0" },
};

ccEvMsgData pcMsg9_07[1] = {
    { 0, 0, "I'm glad the servers are doing\0pretty good.\0" },
};

ccEvMsgData pcMsg9_17[2] = {
    { 1,
      0,
      "100 Friend List! I finally reached\0"
      "100! Yaay!\0" },
    { 0, 0, "But I get so many e-mails every\0day, so an entire day goes by with\0me just replying." },
};

ccEvMsgData pcMsg9_27[2] = {
    { 1, 0, "I got my friend to teach me about\0PC, so I was able to fix my\0cousin's computer!" },
    { 0, 0, "I guess I was the only one who\0thought that she didn't like me.\0I'm so glad." },
};

ccEvMsgData* pcMsg9[48] = {
    pcMsg9_00, pcMsg9_10, pcMsg9_20, pcMsg9_01, pcMsg9_11, pcMsg9_21, pcMsg9_02, pcMsg9_12, pcMsg9_22, pcMsg9_03, pcMsg9_13, pcMsg9_23,
    pcMsg9_04, pcMsg9_14, pcMsg9_24, pcMsg9_05, pcMsg9_15, pcMsg9_25, pcMsg9_06, pcMsg9_16, pcMsg9_26, pcMsg9_07, pcMsg9_17, pcMsg9_27,
    pcMsg9_01, pcMsg9_01, pcMsg9_01, pcMsg9_01, pcMsg9_01, pcMsg9_01, pcMsg9_01, pcMsg9_01, pcMsg9_01, pcMsg9_01, pcMsg9_01, pcMsg9_01,
    pcMsg9_01, pcMsg9_01, pcMsg9_01, pcMsg9_01, pcMsg9_01, pcMsg9_01, pcMsg9_01, pcMsg9_01, pcMsg9_01, pcMsg9_01, pcMsg9_01, pcMsg9_01,
};

ccEvMsgData pcMsg10_00[1] = {
    { 0x100, 0, "Morning!\0\0" },
};

ccEvMsgData pcMsg10_10[1] = {
    { 0, 0, "I hope the cops don't overhear our\0conversation. Well, I'm outta here.\0Later." },
};

ccEvMsgData pcMsg10_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg10_01[1] = {
    { 0, 0, "Your character is pretty cool!\0\0" },
};

ccEvMsgData pcMsg10_11[1] = {
    { 0, 0, "Even though it's only a game, this\0is so cool. I'm loving every minute\0of it." },
};

ccEvMsgData pcMsg10_21[1] = {
    { 0, 0, "The cool ones are awesome to watch.\0\0" },
};

ccEvMsgData pcMsg10_02[2] = {
    { 0x1, 0, "I've seen these 2 really cool\0players. I think they were called\0\"Descendants of Fianna\"..." },
    { 0, 0, "I'd like to see them again.\0\0" },
};

ccEvMsgData pcMsg10_12[1] = {
    { 0, 0, "I'm so glad there's the voice\0recognition feature now. I hated\0using the stupid keyboard." },
};

ccEvMsgData pcMsg10_22[1] = {
    { 0, 0, "We train by killing. That's the\0code of conduct in this world..\0" },
};

ccEvMsgData pcMsg10_03[1] = {
    { 0, 0, "Something must've happened.\0\0" },
};

ccEvMsgData pcMsg10_13[1] = {
    { 0, 0, "Wonder if there's anything else I\0can make money off of...\0" },
};

ccEvMsgData pcMsg10_23[1] = {
    { 0, 0, "What else is there in \"The World?\"\0\0" },
};

ccEvMsgData pcMsg10_04[1] = {
    { 0, 0, "I just got obliterated. \x83\xA9 server\0is a little too tough for\0me... (TT)" },
};

ccEvMsgData pcMsg10_14[1] = {
    { 0, 0, "Damn \x83\xA9 monsters... If this was the\0real world, I wouldn't lose to\0small fry like them!" },
};

ccEvMsgData pcMsg10_24[2] = {
    { 1, 0, "I come out of the big house and the\0family was already disbanded. It's\0going to be tough to live." },
    { 0, 0, "And trying to live clean... Well,\0it's going to be tough.\0" },
};

ccEvMsgData pcMsg10_05[1] = {
    { 0, 0, "I feel kind of betrayed with all\0these problems... I used to like\0this game." },
};

ccEvMsgData pcMsg10_15[1] = {
    { 0, 0, "Is CC Corp. really doing its job?\0Maybe I should go there and ask.\0" },
};

ccEvMsgData pcMsg10_25[2] = {
    { 1, 0, "I met one of the young guys the\0other day. Now, he's clean and a\0father of two.\0" },
    { 0, 0, "It's tough to go clean once you\0step into this world. I'm proud\0of him." },
};

ccEvMsgData pcMsg10_06[1] = {
    { 0, 0, "They don't even know when \x83\xB6 will\0be back online... Can't believe all\0this..." },
};

ccEvMsgData pcMsg10_16[1] = {
    { 0, 0, "But is it really true that this is\0all caused by a virus?\0" },
};

ccEvMsgData pcMsg10_26[1] = {
    { 0, 0, "Damn hackers! The boss just needs\0to say the word, and I'll teach 'em\0a lesson!\0" },
};

ccEvMsgData pcMsg10_07[1] = {
    { 0, 0, "Your character is pretty cool!\0Woah, deja vu...\0" },
};

ccEvMsgData pcMsg10_17[2] = {
    { 1, 0, "The cops are waiting for me outside\0in the real world.\0" },
    { 0, 0, "I wonder what \"The World\" is\0going to look like in seven years\0from now." },
};

ccEvMsgData pcMsg10_27[1] = {
    { 0, 0, "When I get out next time,\0let's meet!\0\0\0" },
};

ccEvMsgData* pcMsg10[48] = {
    pcMsg10_00, pcMsg10_10, pcMsg10_20, pcMsg10_01, pcMsg10_11, pcMsg10_21, pcMsg10_02, pcMsg10_12, pcMsg10_22, pcMsg10_03, pcMsg10_13, pcMsg10_23,
    pcMsg10_04, pcMsg10_14, pcMsg10_24, pcMsg10_05, pcMsg10_15, pcMsg10_25, pcMsg10_06, pcMsg10_16, pcMsg10_26, pcMsg10_07, pcMsg10_17, pcMsg10_27,
    pcMsg10_01, pcMsg10_01, pcMsg10_01, pcMsg10_01, pcMsg10_01, pcMsg10_01, pcMsg10_01, pcMsg10_01, pcMsg10_01, pcMsg10_01, pcMsg10_01, pcMsg10_01,
    pcMsg10_01, pcMsg10_01, pcMsg10_01, pcMsg10_01, pcMsg10_01, pcMsg10_01, pcMsg10_01, pcMsg10_01, pcMsg10_01, pcMsg10_01, pcMsg10_01, pcMsg10_01,
};

ccEvMsgData pcMsg11_00[1] = {
    { 0x100, 0, "Y'know what?\0\0" },
};

ccEvMsgData pcMsg11_10[1] = {
    { 0, 0, "What? What do you want? Stop\0following me around. I'm busy.\0" },
};

ccEvMsgData pcMsg11_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg11_01[1] = {
    { 0, 0, "The items in this town are pretty\0lousy.\0" },
};

ccEvMsgData pcMsg11_11[1] = {
    { 0, 0, "There are some really annoying\0people out there.  What is up with\0Yuckey?!  She totally bugs." },
};

ccEvMsgData pcMsg11_21[1] = {
    { 0, 0, "There's this teacher at school\0we all hate. Let's see how he feels\0when someone throws an eraser at him." },
};

ccEvMsgData pcMsg11_02[1] = {
    { 0, 0, "The items in this town are pretty\0lousy.\0" },
};

ccEvMsgData pcMsg11_12[1] = {
    { 0, 0, "There's this other dude who talks\0like a yakuza. Bet he's a paperboy\0or somethin'." },
};

ccEvMsgData pcMsg11_22[1] = {
    { 0, 0, "This girl asked me out. But she's a\0butter face... Hope I don't run\0into her." },
};

ccEvMsgData pcMsg11_03[1] = {
    { 0, 0, "\"The World's\" servers are always\0crashing.\0" },
};

ccEvMsgData pcMsg11_13[1] = {
    { 0, 0, "Hey, I bet it's his fault that the\0server crashed. It's too weird...\0" },
};

ccEvMsgData pcMsg11_23[1] = {
    { 0, 0, "So what's happening tonight?\0\0" },
};

ccEvMsgData pcMsg11_04[1] = {
    { 0, 0, "They should just open all of them\0and not just \x83\xA9...\0" },
};

ccEvMsgData pcMsg11_14[2] = {
    { 1, 0, "Doesn't Grid bother you? He's\0always mumbling to himself!\0" },
    { 0, 0, "If it's not fun, then don't login\0in the first place! Idiot!\0" },
};

ccEvMsgData pcMsg11_24[2] = {
    { 1, 0, "I asked TASK about how to read \x83\xA9\0and he has no clue! He should pay\0attention!" },
    { 0, 0, "What? Do I know how to read it? Of\0course, it's you-know-what!\0\0" },
};

ccEvMsgData pcMsg11_05[1] = {
    { 0, 0, "I mean, you'd think they would hook\0us up with free service or\0something... really..." },
};

ccEvMsgData pcMsg11_15[2] = {
    { 1, 0, "There's this player named Hayate\0who calls herself a hero but steals\0monsters! Damn coward!" },
    { 0, 0, "I mean come on! Hero? She's read\0too many comics!\0" },
};

ccEvMsgData pcMsg11_25[2] = {
    { 1, 0, "I've got enough problems in this\0world. I don't want any in the game.\0" },
    { 0, 0, "I need to call Kenji. He gets\0sulky. I hate jealous guys.\0" },
};

ccEvMsgData pcMsg11_06[1] = {
    { 0, 0, "They should've made sure about the\0security before this virus got out.\0" },
};

ccEvMsgData pcMsg11_16[1] = {
    { 0, 0, "Isn't Yuji totally out there?! He\0is like such a psycho! I bet he's\0making viruses and stuff." },
};

ccEvMsgData pcMsg11_26[1] = {
    { 0, 0, "I've got so many split ends! I\0permed my hair straight, so I've\0got lots of them." },
};

ccEvMsgData pcMsg11_07[1] = {
    { 0, 0, "Although I complain quite a bit, I\0still like this game you know.\0" },
};

ccEvMsgData pcMsg11_17[1] = {
    { 0, 0, "You know, they're all pretty nice\0people. Who's the one that's\0spreading nasty rumors?" },
};

ccEvMsgData pcMsg11_27[2] = {
    { 1, 0, "The guy that asked me out the other\0day wasn't that bad, though he's\0not very good looking." },
    { 0, 0, "What? I shouldn't judge someone by\0look? That is so lame.\0" },
};

ccEvMsgData* pcMsg11[48] = {
    pcMsg11_00, pcMsg11_10, pcMsg11_20, pcMsg11_01, pcMsg11_11, pcMsg11_21, pcMsg11_02, pcMsg11_12, pcMsg11_22, pcMsg11_03, pcMsg11_13, pcMsg11_23,
    pcMsg11_04, pcMsg11_14, pcMsg11_24, pcMsg11_05, pcMsg11_15, pcMsg11_25, pcMsg11_06, pcMsg11_16, pcMsg11_26, pcMsg11_07, pcMsg11_17, pcMsg11_27,
    pcMsg11_01, pcMsg11_01, pcMsg11_01, pcMsg11_01, pcMsg11_01, pcMsg11_01, pcMsg11_01, pcMsg11_01, pcMsg11_01, pcMsg11_01, pcMsg11_01, pcMsg11_01,
    pcMsg11_01, pcMsg11_01, pcMsg11_01, pcMsg11_01, pcMsg11_01, pcMsg11_01, pcMsg11_01, pcMsg11_01, pcMsg11_01, pcMsg11_01, pcMsg11_01, pcMsg11_01,
};

ccEvMsgData pcMsg12_00[1] = {
    { 0x100, 0, "I'm so bored.\0\0\0" },
};

ccEvMsgData pcMsg12_10[1] = {
    { 0, 0, "Phew... I'm tired now, so I'm\0taking off. Bye.\0\0" },
};

ccEvMsgData pcMsg12_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg12_01[1] = {
    { 0, 0, "...and tired... I need sleep...\0\0" },
};

ccEvMsgData pcMsg12_11[2] = {
    { 0x1, 0, "Hey! That radio show's on tonight!\0\0" },
    { 0, 0, "You know that show, \"Talk ON\"?\0It's soooo hilarious. Talk ON!!\0Right on!" },
};

ccEvMsgData pcMsg12_21[2] = {
    { 0x1, 0, "Lalalala. What was that song?! It\0goes, \"lalalala...\"\0" },
    { 0, 0, "It's been looping in my head\0forever. But I can't remember the\0name of the song." },
};

ccEvMsgData pcMsg12_02[1] = {
    { 0, 0, "...and tired... I need sleep...\0\0" },
};

ccEvMsgData pcMsg12_12[2] = {
    { 0x1, 0, "Speaking of radio, they read my fan\0mail over the air last weekend. It\0was awesome, man!" },
    { 0, 0, "Talk ON! Yeah!\0\0" },
};

ccEvMsgData pcMsg12_22[2] = {
    { 0x1, 0, "Lalalala... you know, THAT song?!\0You know what I'm talking about?\0" },
    { 0, 0, "That's the only part I can\0remember.\0" },
};

ccEvMsgData pcMsg12_03[1] = {
    { 0, 0, "I'm getting kinda hungry. I think\0I'll head out...\0" },
};

ccEvMsgData pcMsg12_13[2] = {
    { 0x1, 0, "Oh no! It's almost time for it to\0start! I'm off. See ya.\0" },
    { 0, 0, "Keep it ON forever, man!\0\0" },
};

ccEvMsgData pcMsg12_23[2] = {
    { 0x1, 0, "Lalalala...\0\0" },
    { 0, 0, "Oh! Now I remember!! You know, it's\0the theme song of that one show...\0what was it called???" },
};

ccEvMsgData pcMsg12_04[1] = {
    { 0, 0, "Damn... Think it's time to log\0off...\0" },
};

ccEvMsgData pcMsg12_14[2] = {
    { 1, 0, "Oh yeah. I think I still have\0postcards to send to the radio\0station." },
    { 0, 0, "E-mails are the norm, but I still\0like snail mail.\0" },
};

ccEvMsgData pcMsg12_24[1] = {
    { 0, 0, "You know, I play the game because I\0don't have much to do, but there's\0not much to do here, either." },
};

ccEvMsgData pcMsg12_05[1] = {
    { 0, 0, "Servers are flaky... Thinking about\0logging out...\0" },
};

ccEvMsgData pcMsg12_15[2] = {
    { 1, 0, "We don't get \"Sumi Sumi Night\" in\0our area.\0" },
    { 0, 0, "But I think if I move the antenna\0I can hear it. It's not that bad.\0" },
};

ccEvMsgData pcMsg12_25[2] = {
    { 1, 0, "Servers are flaky, but I'm kinda\0feeling flaky these days, too.\0" },
    { 0, 0, "I seem like I haven't got a lot on\0my mind, but I'm thinking... like\0about lunch tomorrow and stuff." },
};

ccEvMsgData pcMsg12_06[1] = {
    { 0, 0, "I'm glad they figured out the\0problem... OK, I'm going to log\0out now..." },
};

ccEvMsgData pcMsg12_16[2] = {
    { 1, 0, "Hey, I should write some postcards\0right now. I send out about 50 a\0month." },
    { 0, 0, "Of course, I don't get any replies\0back...\0" },
};

ccEvMsgData pcMsg12_26[2] = {
    { 1, 0, "I need to get a job soon though. I\0don't have much money left.\0\0" },
    { 0, 0, "I'm getting tired of instant\0noodles and I have to pay my\0monthly fees as well.\0" },
};

ccEvMsgData pcMsg12_07[1] = {
    { 0, 0, "I think it's time to leave... But I\0can't stop...\0" },
};

ccEvMsgData pcMsg12_17[2] = {
    { 1, 0, "I need to figure out the reason why\0I am so bored and deal with it.\0Let's see..." },
    { 0, 0, "No job, no money, my girlfriend\0left me, and don't have friends\0either. OK, I'm depressed." },
};

ccEvMsgData pcMsg12_27[2] = {
    { 1, 0, "I'm hungry. I've got no job, so I\0have no income. I don't even have\0money to buy food." },
    { 0, 0, "I sometimes wish the GP that I have\0in \"The World\" was real money.\0" },
};

ccEvMsgData* pcMsg12[48] = {
    pcMsg12_00, pcMsg12_10, pcMsg12_20, pcMsg12_01, pcMsg12_11, pcMsg12_21, pcMsg12_02, pcMsg12_12, pcMsg12_22, pcMsg12_03, pcMsg12_13, pcMsg12_23,
    pcMsg12_04, pcMsg12_14, pcMsg12_24, pcMsg12_05, pcMsg12_15, pcMsg12_25, pcMsg12_06, pcMsg12_16, pcMsg12_26, pcMsg12_07, pcMsg12_17, pcMsg12_27,
    pcMsg12_01, pcMsg12_01, pcMsg12_01, pcMsg12_01, pcMsg12_01, pcMsg12_01, pcMsg12_01, pcMsg12_01, pcMsg12_01, pcMsg12_01, pcMsg12_01, pcMsg12_01,
    pcMsg12_01, pcMsg12_01, pcMsg12_01, pcMsg12_01, pcMsg12_01, pcMsg12_01, pcMsg12_01, pcMsg12_01, pcMsg12_01, pcMsg12_01, pcMsg12_01, pcMsg12_01,
};

ccEvMsgData pcMsg13_00[1] = {
    { 0x100, 0, "This kinda bugs me...\0\0" },
};

ccEvMsgData pcMsg13_10[1] = {
    { 0, 0, "So many questions in life... Why,\0why, why? That's the infinite\0question." },
};

ccEvMsgData pcMsg13_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg13_01[1] = {
    { 0, 0, "There's always people here... What\0do they all do for a living?\0" },
};

ccEvMsgData pcMsg13_11[1] = {
    { 0, 0, "Why am I not leveling up? I've\0fought so many enemies.\0" },
};

ccEvMsgData pcMsg13_21[1] = {
    { 0, 0, "Lotta ships passed by on this\0river, but now you don't see any.\0What happened?" },
};

ccEvMsgData pcMsg13_02[1] = {
    { 0, 0, "Orca of Azure Sea... I haven't seen\0him in a while... I wonder why?\0" },
};

ccEvMsgData pcMsg13_12[1] = {
    { 0, 0, "I started this at 8AM and when I\0looked at the clock, it was 8AM\0again... That's scary." },
};

ccEvMsgData pcMsg13_22[1] = {
    { 0, 0, "Hey, do ya think that Balmung's\0sleeves were modeled after Elvis?\0" },
};

ccEvMsgData pcMsg13_03[1] = {
    { 0, 0, "It hasn't been that long since the\0server crashed... but there's still\0so many people..." },
};

ccEvMsgData pcMsg13_13[1] = {
    { 0, 0, "The day the server crashed, my\0relationship also crashed.\0" },
};

ccEvMsgData pcMsg13_23[1] = {
    { 0, 0, "Hey, do Grunties eat Grunty veggies\0raw? Oh man?!\0" },
};

ccEvMsgData pcMsg13_04[1] = {
    { 0, 0, "They opened up \x83\xA9 server, but when\0are they opening \x83\xB0 and \x83\xB6?\0\0" },
};

ccEvMsgData pcMsg13_14[1] = {
    { 0, 0, "Carmina Gadelica is filled with\0buildings, but we can't enter any\0of them." },
};

ccEvMsgData pcMsg13_24[1] = {
    { 0, 0, "I wonder what those vehicles in\0Carmina Gadelica fly on?\0" },
};

ccEvMsgData pcMsg13_05[1] = {
    { 0, 0, "Why do they keep having server\0problems?\0" },
};

ccEvMsgData pcMsg13_15[1] = {
    { 0, 0, "Why are there server problems on\0the day that I can play? Stupid\0Murphy's Law... :(" },
};

ccEvMsgData pcMsg13_25[1] = {
    { 0, 0, "Why do things that I want to buy go\0on sale when I have no money?\0" },
};

ccEvMsgData pcMsg13_06[1] = {
    { 0, 0, "With the virus still around, why\0are there still so many people here?\0" },
};

ccEvMsgData pcMsg13_16[1] = {
    { 0, 0, "I'm surprised that the servers are\0still working.\0" },
};

ccEvMsgData pcMsg13_26[1] = {
    { 0, 0, "The background is totally messed\0up, but the characters aren't. I\0wonder why." },
};

ccEvMsgData pcMsg13_07[1] = {
    { 0, 0, "It feels like there's something\0different... wonder what happened\0in \"The World?\"" },
};

ccEvMsgData pcMsg13_17[1] = {
    { 0, 0, "It feels like something's been\0lifted. Why is that?\0" },
};

ccEvMsgData pcMsg13_27[1] = {
    { 0, 0, "So why did those people fall into\0comas?\0" },
};

ccEvMsgData* pcMsg13[48] = {
    pcMsg13_00, pcMsg13_10, pcMsg13_20, pcMsg13_01, pcMsg13_11, pcMsg13_21, pcMsg13_02, pcMsg13_12, pcMsg13_22, pcMsg13_03, pcMsg13_13, pcMsg13_23,
    pcMsg13_04, pcMsg13_14, pcMsg13_24, pcMsg13_05, pcMsg13_15, pcMsg13_25, pcMsg13_06, pcMsg13_16, pcMsg13_26, pcMsg13_07, pcMsg13_17, pcMsg13_27,
    pcMsg13_01, pcMsg13_01, pcMsg13_01, pcMsg13_01, pcMsg13_01, pcMsg13_01, pcMsg13_01, pcMsg13_01, pcMsg13_01, pcMsg13_01, pcMsg13_01, pcMsg13_01,
    pcMsg13_01, pcMsg13_01, pcMsg13_01, pcMsg13_01, pcMsg13_01, pcMsg13_01, pcMsg13_01, pcMsg13_01, pcMsg13_01, pcMsg13_01, pcMsg13_01, pcMsg13_01,
};

ccEvMsgData pcMsg14_00[1] = {
    { 0x100, 0, "Cats are so cute!\0\0" },
};

ccEvMsgData pcMsg14_10[1] = {
    { 0, 0, "Meow! Oh wait, my cats are calling\0me. I gotta go.\0" },
};

ccEvMsgData pcMsg14_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg14_01[1] = {
    { 0, 0, "I just love their paws...\0\0" },
};

ccEvMsgData pcMsg14_11[2] = {
    { 0x1, 0, "He-ow! That's my new greeting.\0\0" },
    { 0, 0, "What do you think? It's half human\0and half cat. Pretty cool, huh?\0" },
};

ccEvMsgData pcMsg14_21[1] = {
    { 0, 0, "Let me introduce my cats. Maine, a\0Maine Coon and Blue, a Blue\0Russian. Creative names, eh?" },
};

ccEvMsgData pcMsg14_02[1] = {
    { 0, 0, "Cats sitting out in the sun always\0look so content.\0" },
};

ccEvMsgData pcMsg14_12[2] = {
    { 0x1, 0, "All the cat lovers out there will\0probably use it. It'll spread like\0wildfire." },
    { 0, 0, "Do you think it'll be popular?\0\0" },
};

ccEvMsgData pcMsg14_22[1] = {
    { 0, 0, "Cats sound like babies when they\0cry at night. Kinda creepy! But\0also cute at the same time..." },
};

ccEvMsgData pcMsg14_03[1] = {
    { 0, 0, "My cat stays up with me when I\0drink. I know it's for food, but\0it's kinda nice." },
};

ccEvMsgData pcMsg14_13[1] = {
    { 0, 0, "I bought the best cat toys! Made\0from 100%% cat hair. I just\0love cats." },
};

ccEvMsgData pcMsg14_23[1] = {
    { 0, 0, "I wanna be more cat-like and cute.\0Can guys wear those cat ears? Have\0you seen any guys wearing 'em?" },
};

ccEvMsgData pcMsg14_04[1] = {
    { 0, 0, "My cat always bites me... =)\0\0" },
};

ccEvMsgData pcMsg14_14[1] = {
    { 0, 0, "I have a tendency to hunch and my\0mom always yell at me.\0" },
};

ccEvMsgData pcMsg14_24[1] = {
    { 0, 0, "When I go to a strange place, I\0just need to spend some time with\0the cats." },
};

ccEvMsgData pcMsg14_05[1] = {
    { 0, 0, "You're not supposed to feed onions\0or leeks to cats.\0" },
};

ccEvMsgData pcMsg14_28[2] = {
    { 0x1, 0, "I'm actually pretty agile because I\0love cats!\0\0" },
    { 0, 0, "I've been practicing the Chinese\0martial art Cat Punch! It's not\0that powerful though." },
};

ccEvMsgData pcMsg14_29[1] = {
    { 0, 0, "My cat was asleep on my dad's car,\0so I decided to take a nap as well\0and got yelled at." },
};

ccEvMsgData pcMsg14_15[1] = {
    { 0, 0, "You're not supposed to feed onions\0or leeks to cats.\0" },
};

ccEvMsgData pcMsg14_30[1] = {
    { 0, 0, "Like my cats, I can't eat hot food.\0I have to let it get cold before I\0eat anything." },
};

ccEvMsgData pcMsg14_31[1] = {
    { 0, 0, "I put cat ears on when I went out\0the other day and it felt GOOD.\0" },
};

ccEvMsgData pcMsg14_07[1] = {
    { 0, 0, "I think I can understand what cats\0are saying these days...\0" },
};

ccEvMsgData pcMsg14_17[2] = {
    { 1, 0, "There's actually this girl that\0I've kind of got a crush on.\0" },
    { 0, 0, "She and I just have the greatest\0conversation about cats! I'm not\0gonna tell you who she is though." },
};

ccEvMsgData pcMsg14_27[2] = {
    { 1, 0, "zzzxsssssssssssssssssssssssssssss\0sssssssssssssssssssssssssssssssss\0ssoookiiiiiiiiiiiiiii" },
    { 0, 0, "......\0Oh, damn, my cat keeps stepping on\0my keyboard! Meow!" },
};

ccEvMsgData* pcMsg14[48] = {
    pcMsg14_00, pcMsg14_10, pcMsg14_20, pcMsg14_01, pcMsg14_11, pcMsg14_21, pcMsg14_02, pcMsg14_12, pcMsg14_22, pcMsg14_03, pcMsg14_13, pcMsg14_23,
    pcMsg14_04, pcMsg14_14, pcMsg14_24, pcMsg14_05, pcMsg14_28, pcMsg14_29, pcMsg14_15, pcMsg14_30, pcMsg14_31, pcMsg14_07, pcMsg14_17, pcMsg14_27,
    pcMsg14_01, pcMsg14_01, pcMsg14_01, pcMsg14_01, pcMsg14_01, pcMsg14_01, pcMsg14_01, pcMsg14_01, pcMsg14_01, pcMsg14_01, pcMsg14_01, pcMsg14_01,
    pcMsg14_01, pcMsg14_01, pcMsg14_01, pcMsg14_01, pcMsg14_01, pcMsg14_01, pcMsg14_01, pcMsg14_01, pcMsg14_01, pcMsg14_01, pcMsg14_01, pcMsg14_01,
};

ccEvMsgData pcMsg15_00[1] = {
    { 0x100, 0, "Hiya! You wanna trade?\0\0" },
};

ccEvMsgData pcMsg15_10[2] = {
    { 0x1, 0, "...What? Nothing?! I thought I\0wrote the whole script! It must've\0been a dream!\0" },
    { 0, 0, "This is definitely not good. I'd\0better get started right away.\0Catch you later." },
};

ccEvMsgData pcMsg15_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg15_01[2] = {
    { 0x1, 0, "Back when I worked in the office,\0dinner was a pain, but now that I\0work at home..." },
    { 0, 0, "...lunch is also a pain...\0\0" },
};

ccEvMsgData pcMsg15_11[2] = {
    { 0x1, 0, "I really shouldn't be doing this. I\0have a deadline to meet.\0" },
    { 0, 0, "But I just can't help it... This is\0so addicting...\0" },
};

ccEvMsgData pcMsg15_21[2] = {
    { 0x1, 0, "Hey, what're you having for dinner?\0Let's see, I had fried rice\0yesterday and curry today..." },
    { 0, 0, "Hey, wait a sec! How about curry\0fried rice?! Call me Chef Gyokuro\0from now on.\0" },
};

ccEvMsgData pcMsg15_02[2] = {
    { 0x1, 0, "I work at home, but they started\0construction so I can't get\0anything done during the day..." },
    { 0, 0, "So, I decided to work at night.\0When am I supposed to sleep?\0" },
};

ccEvMsgData pcMsg15_12[2] = {
    { 0x1, 0, "I heard people are dishing out real\0money for rare items. CC bans that\0kind of action... but oh well..." },
    { 0, 0, "I don't want it that bad... I can\0barely make my rent as is... I hope\0I can pay my bills this month..." },
};

ccEvMsgData pcMsg15_22[2] = {
    { 0x1, 0, "If I only had a girlfriend I\0wouldn't have to worry about eating\0out alone..." },
    { 0, 0, "Then we could feed each other as\0well... It's so lonely eating by\0myself..." },
};

ccEvMsgData pcMsg15_03[1] = {
    { 0, 0, "I got a damn cold sore.\0\0" },
};

ccEvMsgData pcMsg15_13[2] = {
    { 0x1, 0, "Well, I'd better get back to work.\0...\0" },
    { 0, 0, "OK, just one more level...\0\0" },
};

ccEvMsgData pcMsg15_23[2] = {
    { 0x1, 0, "Oh yeah, I poured curry over some\0fried rice and it was great. It'll\0revolutionize menus from now on." },
    { 0, 0, "I should've studied cooking. Think\0it's too late to become a chef?\0" },
};

ccEvMsgData pcMsg15_04[1] = {
    { 0, 0, "You know a good ramen place?\0\0" },
};

ccEvMsgData pcMsg15_14[2] = {
    { 1, 0, "It feels different when I pull an\0all-nighter for work than when I\0play a game.\0" },
    { 0, 0, "I wonder if the people who debug\0games feel the same way.\0" },
};

ccEvMsgData pcMsg15_24[2] = {
    { 1, 0, "I'm really into this home therapy\0stuff. But I can't tell if it\0actually works.\0" },
    { 0, 0, "Of course a girlfriend would be the\0best therapy. Heh heh.\0" },
};

ccEvMsgData pcMsg15_05[1] = {
    { 0, 0, "I had this great nose-hair that I\0kept, but I lost it... What am I\0supposed to do?" },
};

ccEvMsgData pcMsg15_15[1] = {
    { 0, 0, "The person who does illustrations\0for my column changed. Artists are\0a really weird group of people." },
};

ccEvMsgData pcMsg15_25[2] = {
    { 1, 0, "Can you type without looking? I'm\0pretty good because of my work, but\0not perfect." },
    { 0, 0, "I just have to look sometimes to\0make sure my fingers are on the\0right keys..." },
};

ccEvMsgData pcMsg15_06[1] = {
    { 0, 0, "Don't you just hate it when\0your nose starts to itch when\0you're out?" },
};

ccEvMsgData pcMsg15_16[1] = {
    { 0, 0, "It would be great if my job was to\0play \"The World.\"\0" },
};

ccEvMsgData pcMsg15_26[1] = {
    { 0, 0, "I'm getting bored of regular food,\0so I've been creating new menus.\0Eel ramen is pretty good!" },
};

ccEvMsgData pcMsg15_07[1] = {
    { 0, 0, "Heh heh heh, I got a girlfriend. I\0met her here.\0" },
};

ccEvMsgData pcMsg15_17[2] = {
    { 1, 0, "Huh? I should be working?  Oh,\0work...\0" },
    { 0, 0, "I'm glad I didn't have to beta-test\0this game...\0" },
};

ccEvMsgData pcMsg15_27[2] = {
    { 1, 0, "I love having a girlfriend! I don't\0have to worry about dinner and\0things like that anymore." },
    { 0, 0, "I haven't met her in real life yet\0though, but I'm sure she's great.\0...I hope.\0" },
};

ccEvMsgData* pcMsg15[48] = {
    pcMsg15_00, pcMsg15_10, pcMsg15_20, pcMsg15_01, pcMsg15_11, pcMsg15_21, pcMsg15_02, pcMsg15_12, pcMsg15_22, pcMsg15_03, pcMsg15_13, pcMsg15_23,
    pcMsg15_04, pcMsg15_14, pcMsg15_24, pcMsg15_05, pcMsg15_15, pcMsg15_25, pcMsg15_06, pcMsg15_16, pcMsg15_26, pcMsg15_07, pcMsg15_17, pcMsg15_27,
    pcMsg15_01, pcMsg15_01, pcMsg15_01, pcMsg15_01, pcMsg15_01, pcMsg15_01, pcMsg15_01, pcMsg15_01, pcMsg15_01, pcMsg15_01, pcMsg15_01, pcMsg15_01,
    pcMsg15_01, pcMsg15_01, pcMsg15_01, pcMsg15_01, pcMsg15_01, pcMsg15_01, pcMsg15_01, pcMsg15_01, pcMsg15_01, pcMsg15_01, pcMsg15_01, pcMsg15_01,
};

ccEvMsgData pcMsg16_00[1] = {
    { 0x100, 0, "Good Morning! Or is it good\0afternoon?\0" },
};

ccEvMsgData pcMsg16_10[1] = {
    { 0, 0, "I shouldn't be talking about\0this... it's really embarrassing.\0It's only going to get worse." },
};

ccEvMsgData pcMsg16_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg16_01[2] = {
    { 0x1, 0, "During summer, I long for the\0biting chill of winter.\0" },
    { 0, 0, "And in winter, I miss the glaring\0hot summer sun... Am I selfish?\0" },
};

ccEvMsgData pcMsg16_11[2] = {
    { 0x1, 0, "I swear I had loads of cash in\0here, but there's barely anything\0in my wallet now..." },
    { 0, 0, "Don't you ever dream of episodes\0like that?\0" },
};

ccEvMsgData pcMsg16_21[1] = {
    { 0, 0, "Sometimes I take a nap and end up\0sleeping the entire day.\0" },
};

ccEvMsgData pcMsg16_02[2] = {
    { 0x1, 0, "I eat ice cream next to the heater\0in the winter...\0" },
    { 0, 0, "And eat hot stew by the AC in the\0summer... Is that wrong?\0" },
};

ccEvMsgData pcMsg16_12[1] = {
    { 0, 0, "Yeah, like when you're looking for\0something only to find it in you\0own hand." },
};

ccEvMsgData pcMsg16_22[1] = {
    { 0, 0, "I went shopping yesterday, but I\0was wearing my shoes on the\0wrong feet." },
};

ccEvMsgData pcMsg16_03[1] = {
    { 0, 0, "I went out to eat and couldn't\0decide what to order, and then\0forgot what I ordered..." },
};

ccEvMsgData pcMsg16_13[1] = {
    { 0, 0, "Sometimes, I forget to have breakfast,\0but I think I'll make it up at lunch and\0end up not eating anything at all." },
};

ccEvMsgData pcMsg16_23[2] = {
    { 0x1, 0, "Listen to this; I'm such a\0romantic... I look up at the summer\0sky filled..." },
    { 0, 0, "...with fireworks and stop in my\0tracks to touch the snowflakes that\0whirl in the winter sky...\0" },
};

ccEvMsgData pcMsg16_04[1] = {
    { 0, 0, "You ever lost sleep trying to\0remember something and then slept\0all day?" },
};

ccEvMsgData pcMsg16_14[1] = {
    { 0, 0, "I know guys playing as girls, but I\0wonder if any girls play as guys?\0" },
};

ccEvMsgData pcMsg16_24[1] = {
    { 0, 0, "Have you ever bought the full\0screen version of a DVD when you\0actually wanted wide screen?" },
};

ccEvMsgData pcMsg16_05[1] = {
    { 0, 0, "You ever thought you lost one of\0your contacts and then found you\0had both in one eye?" },
};

ccEvMsgData pcMsg16_15[1] = {
    { 0, 0, "As soon as I got out of the house\0it started pouring. I hate life.\0" },
};

ccEvMsgData pcMsg16_25[1] = {
    { 0, 0, "Why do the fish bite when I'm\0just about ready to leave? Is it\0just me?" },
};

ccEvMsgData pcMsg16_06[1] = {
    { 0, 0, "The other day I got a nice warm can\0of orange juice from the vending\0machine...\0" },
};

ccEvMsgData pcMsg16_16[1] = {
    { 0, 0, "Last time I went grocery shopping,\0I put ice cream in the fridge by\0mistake." },
};

ccEvMsgData pcMsg16_26[1] = {
    { 0, 0, "My nose started bleeding when I was\0brushing my teeth. You should have\0seen the bathroom!" },
};

ccEvMsgData pcMsg16_07[1] = {
    { 0, 0, "Don't you sometimes end up with\0curry when you're making stew?\0...or am I the only one?" },
};

ccEvMsgData pcMsg16_17[1] = {
    { 0, 0, "I waved for a cab and some guy on\0the other side of the street waved\0me back." },
};

ccEvMsgData pcMsg16_27[2] = {
    { 1, 0, "How does your hair look in the\0morning? I always have to take a\0shower or it just stays up!" },
    { 0, 0, "I'm just imagining things when I\0feel like I've lost hair in the\0back of my head, right?" },
};

ccEvMsgData* pcMsg16[48] = {
    pcMsg16_00, pcMsg16_10, pcMsg16_20, pcMsg16_01, pcMsg16_11, pcMsg16_21, pcMsg16_02, pcMsg16_12, pcMsg16_22, pcMsg16_03, pcMsg16_13, pcMsg16_23,
    pcMsg16_04, pcMsg16_14, pcMsg16_24, pcMsg16_05, pcMsg16_15, pcMsg16_25, pcMsg16_06, pcMsg16_16, pcMsg16_26, pcMsg16_07, pcMsg16_17, pcMsg16_27,
    pcMsg16_01, pcMsg16_01, pcMsg16_01, pcMsg16_01, pcMsg16_01, pcMsg16_01, pcMsg16_01, pcMsg16_01, pcMsg16_01, pcMsg16_01, pcMsg16_01, pcMsg16_01,
    pcMsg16_01, pcMsg16_01, pcMsg16_01, pcMsg16_01, pcMsg16_01, pcMsg16_01, pcMsg16_01, pcMsg16_01, pcMsg16_01, pcMsg16_01, pcMsg16_01, pcMsg16_01,
};

ccEvMsgData pcMsg17_00[1] = {
    { 0x100, 0, "Hello! Have you gotten used to\0the game?\0" },
};

ccEvMsgData pcMsg17_10[1] = {
    { 0, 0, "Um... I gotta go to the bathroom.\0I'll talk to you later.\0" },
};

ccEvMsgData pcMsg17_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg17_01[2] = {
    { 0x1, 0, "Random keywords are convenient, but\0if you're not careful you can end\0up in a high level area." },
    { 0, 0, "It might be best to use words that\0can control levels in the beginning.\0" },
};

ccEvMsgData pcMsg17_11[2] = {
    { 0x1, 0, "Do you have any pets? I have a cat\0and she's adorable!!\0" },
    { 0, 0, "...Oh no! I forgot to feed\0her!!! Bye!!\0" },
};

ccEvMsgData pcMsg17_21[1] = {
    { 0, 0, "I've been pulling all-nighters\0playing this game. I'm running on\0pure adrenaline now." },
};

ccEvMsgData pcMsg17_02[2] = {
    { 0x1, 0, "Random keywords are convenient, but\0if you're not careful you can end\0up in a high level area." },
    { 0, 0, "It might be best to use words that\0can control levels in the beginning.\0" },
};

ccEvMsgData pcMsg17_12[2] = {
    { 0x1, 0, "Do you have any pets? I have a cat.\0\0" },
    { 0, 0, "I was talking to Meowman about cats\0the other day. You think I'm bad?!\0Try talking to him!" },
};

ccEvMsgData pcMsg17_22[1] = {
    { 0, 0, "I'm trying to break the record. 48\0hours non-stop! I don't know how\0much longer I can go, though." },
};

ccEvMsgData pcMsg17_03[1] = {
    { 0, 0, "I sometimes see something weird in\0the sky... Do you know what it is?\0" },
};

ccEvMsgData pcMsg17_13[1] = {
    { 0, 0, "The server crash was OK, but I had\0to reset everything and start all\0over... Oh well..." },
};

ccEvMsgData pcMsg17_23[1] = {
    { 0, 0, "It was hard for me when I played\0all night too... but \"The World\"\0is so much fun!" },
};

ccEvMsgData pcMsg17_04[1] = {
    { 0, 0, "If you want to use powerful\0weapons, you need to raise your\0level." },
};

ccEvMsgData pcMsg17_14[1] = {
    { 0, 0, "My neighbor's cat and my cat seem\0to be getting along! If they have\0kittens, you can have one." },
};

ccEvMsgData pcMsg17_24[1] = {
    { 0, 0, "I wish \"The World\" had cats.\0Grunties are cute, but I don't like\0their burping. :-)" },
};

ccEvMsgData pcMsg17_05[1] = {
    { 0, 0, "Saving is good to avoid cats\0hitting the reset button...\0" },
};

ccEvMsgData pcMsg17_28[1] = {
    { 0, 0, "Cats are so nice and warm! I always\0sleep with my cats. Well, not in\0the summer though." },
};

ccEvMsgData pcMsg17_29[1] = {
    { 0, 0, "It feels like my connection is slow.\0I guess its time for me to upgrade\0to a rocket or linear connection." },
};

ccEvMsgData pcMsg17_15[1] = {
    { 0, 0, "Saving is good to avoid cats\0hitting the reset button...\0" },
};

ccEvMsgData pcMsg17_30[2] = {
    { 0x1, 0, "Did I tell you my cat's name? It's\0Bon Soir Francois! Isn't it an\0elegant name?\0" },
    { 0, 0, "Of course it was born in Japan,\0but...\0" },
};

ccEvMsgData pcMsg17_31[1] = {
    { 0, 0, "I changed to rocket connection, and\0it's ultra fast! 1GB/sec!\0" },
};

ccEvMsgData pcMsg17_07[1] = {
    { 0, 0, "I'm only playing 1 hour a day!\0...starting tomorrow =)\0" },
};

ccEvMsgData pcMsg17_17[2] = {
    { 1, 0, "Nekoski and I have been talking\0about cats! He's so weird and\0funny!" },
    { 0, 0, "He says, \"If you like cats, do you\0like me too?\" Isn't that funny?\0" },
};

ccEvMsgData pcMsg17_27[2] = {
    { 1, 0, "Oh, I bought the Cat Toilet! I\0thought it would be good, but...\0" },
    { 0, 0, "Cats hate water, so they won't use\0it! :-(\0" },
};

ccEvMsgData* pcMsg17[48] = {
    pcMsg17_00, pcMsg17_10, pcMsg17_20, pcMsg17_01, pcMsg17_11, pcMsg17_21, pcMsg17_02, pcMsg17_12, pcMsg17_22, pcMsg17_03, pcMsg17_13, pcMsg17_23,
    pcMsg17_04, pcMsg17_14, pcMsg17_24, pcMsg17_05, pcMsg17_28, pcMsg17_29, pcMsg17_15, pcMsg17_30, pcMsg17_31, pcMsg17_07, pcMsg17_17, pcMsg17_27,
    pcMsg17_01, pcMsg17_01, pcMsg17_01, pcMsg17_01, pcMsg17_01, pcMsg17_01, pcMsg17_01, pcMsg17_01, pcMsg17_01, pcMsg17_01, pcMsg17_01, pcMsg17_01,
    pcMsg17_01, pcMsg17_01, pcMsg17_01, pcMsg17_01, pcMsg17_01, pcMsg17_01, pcMsg17_01, pcMsg17_01, pcMsg17_01, pcMsg17_01, pcMsg17_01, pcMsg17_01,
};

ccEvMsgData pcMsg18_00[1] = {
    { 0x100, 0, "Hey, what's up?\0\0" },
};

ccEvMsgData pcMsg18_10[1] = {
    { 0, 0, "I'm having trouble writing my new\0song. I can't make it rhyme right.\0I'm going to sit on it for a while." },
};

ccEvMsgData pcMsg18_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg18_01[1] = {
    { 0, 0, "It's good to stock up on scrolls in\0the beginning since you don't have\0that many skills." },
};

ccEvMsgData pcMsg18_11[1] = {
    { 0, 0, "I've started rapping. It's a great\0way to unwind. Check, check it out.\0" },
};

ccEvMsgData pcMsg18_21[1] = {
    { 0, 0, "I lived in Russia for a year. I can\0speak a little Russian, so I'll\0teach you sometime." },
};

ccEvMsgData pcMsg18_02[1] = {
    { 0, 0, "Saving often at the Recorder is\0common sense. Oh $hit! I have\0homework!" },
};

ccEvMsgData pcMsg18_12[2] = {
    { 0x1, 0, "But I'm a beginner so they\0won't let me scratch or\0do the turntables." },
    { 0, 0, "WHAT?! Rappers and DJs are\0different?!\0" },
};

ccEvMsgData pcMsg18_22[2] = {
    { 0x1, 0, "Here's a Russian word for the day.\0Vodka. How's that?\0" },
    { 0, 0, "Doesn't get any more Russian\0than that.\0" },
};

ccEvMsgData pcMsg18_03[2] = {
    { 0x1, 0, "I became friends with this guy\0Kikurin the other day, and it turns\0out he WAS my friend!" },
    { 0, 0, "Isn't that funny?\0\0" },
};

ccEvMsgData pcMsg18_13[1] = {
    { 0, 0, "I was just rappin' since da server\0was down. Da name's Borscht, drop\0me a line.\0" },
};

ccEvMsgData pcMsg18_23[2] = {
    { 0x1, 0, "Here's a Russian word for the day.\0Gorbachev. How's that?\0" },
    { 0, 0, "Sounds totally Russian.\0\0" },
};

ccEvMsgData pcMsg18_04[1] = {
    { 0, 0, "My favorite band is going to break\0up... Leave me alone...\0" },
};

ccEvMsgData pcMsg18_28[1] = {
    { 0, 0, "TOSHIKI, thank you for the dreams!\0\0" },
};

ccEvMsgData pcMsg18_29[1] = {
    { 0, 0, "I'm sad that HEX is disbanding, but\0it's okay. Thanks for the memories.\0" },
};

ccEvMsgData pcMsg18_14[1] = {
    { 0, 0, "My favorite band is going to break\0up... Leave me alone...\0" },
};

ccEvMsgData pcMsg18_30[1] = {
    { 0, 0, "I love all of their songs, but the\0best is \"Silent Rain.\" That is a\0masterpiece." },
};

ccEvMsgData pcMsg18_31[1] = {
    { 0, 0, "I was so depressed that I couldn't\0eat anything for three days! But\0I'm all right now." },
};

ccEvMsgData pcMsg18_06[1] = {
    { 0, 0, "My friend is moving... We just got\0to know each other...\0" },
};

ccEvMsgData pcMsg18_16[2] = {
    { 1, 0, "My friends asked me to come see\0them practice, so I went, but they\0were just sitting in the dark." },
    { 0, 0, "I went in, and then there was this\0sound from nowhere! Freaky, man.\0" },
};

ccEvMsgData pcMsg18_26[2] = {
    { 1, 0, "I want a cap like Tetsuya from\0Oregon Ash, but I have no money!\0" },
    { 0, 0, "I mean, come on. I can't wear one\0from last year!\0" },
};

ccEvMsgData pcMsg18_07[1] = {
    { 0, 0, "The net is just great! I can meet\0my friend here no matter how far\0away they live!" },
};

ccEvMsgData pcMsg18_17[2] = {
    { 1, 0, "I got a call to be a part of Oregon\0Ash from Tetsuya!\0" },
    { 0, 0, "It's so amazing! I'm going to be\0big, I tell ya!\0" },
};

ccEvMsgData pcMsg18_27[2] = {
    { 1, 0, "I started to grow a goatie, but my\0friends all laugh at me!\0" },
    { 0, 0, "They just don't get the beauty\0of it!\0\0\0" },
};

ccEvMsgData* pcMsg18[48] = {
    pcMsg18_00, pcMsg18_10, pcMsg18_20, pcMsg18_01, pcMsg18_11, pcMsg18_21, pcMsg18_02, pcMsg18_12, pcMsg18_22, pcMsg18_03, pcMsg18_13, pcMsg18_23,
    pcMsg18_04, pcMsg18_28, pcMsg18_29, pcMsg18_14, pcMsg18_30, pcMsg18_31, pcMsg18_06, pcMsg18_16, pcMsg18_26, pcMsg18_07, pcMsg18_17, pcMsg18_27,
    pcMsg18_01, pcMsg18_01, pcMsg18_01, pcMsg18_01, pcMsg18_01, pcMsg18_01, pcMsg18_01, pcMsg18_01, pcMsg18_01, pcMsg18_01, pcMsg18_01, pcMsg18_01,
    pcMsg18_01, pcMsg18_01, pcMsg18_01, pcMsg18_01, pcMsg18_01, pcMsg18_01, pcMsg18_01, pcMsg18_01, pcMsg18_01, pcMsg18_01, pcMsg18_01, pcMsg18_01,
};

ccEvMsgData pcMsg19_00[1] = {
    { 0x100, 0, "Heh heh heh.\0\0" },
};

ccEvMsgData pcMsg19_10[2] = {
    { 0x1, 0, "Heh heh. Now how should I take\0advantage of them next time?\0" },
    { 0, 0, "Hey! Don't eavesdrop! I'm still\0working on it.\0\0" },
};

ccEvMsgData pcMsg19_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg19_01[1] = {
    { 0, 0, "I heard that if you wander around\0here it raises your defense, heh\0heh heh." },
};

ccEvMsgData pcMsg19_11[1] = {
    { 0, 0, "The Mac Anu bridge is pretty old so\0there's a chance you might fall\0through. Careful when you cross..." },
};

ccEvMsgData pcMsg19_21[2] = {
    { 0x1, 0, "Hey, isn't that Balmung?!\0\0" },
    { 0, 0, "You looked! Haha, what a nerd.\0\0" },
};

ccEvMsgData pcMsg19_02[1] = {
    { 0, 0, "I heard that if you wander around\0here, it raises your attack power,\0heh heh heh." },
};

ccEvMsgData pcMsg19_12[2] = {
    { 0x1, 0, "There's so many guys who lie to\0you. Newbies get tricked a lot.\0" },
    { 0, 0, "Hey, you should be careful too,\0you know.\0" },
};

ccEvMsgData pcMsg19_22[1] = {
    { 0, 0, "Hey, I saw 10,000GPs on the ground\0in back of an alley. Really, check\0it out!" },
};

ccEvMsgData pcMsg19_03[1] = {
    { 0, 0, "I heard that if you wander around\0here, it raises your max HP, heh\0heh heh." },
};

ccEvMsgData pcMsg19_13[1] = {
    { 0, 0, "Hey, did you know that if your\0party dies on the field, you have\0to take home the dirt on the field?" },
};

ccEvMsgData pcMsg19_23[1] = {
    { 0, 0, "Hey, this is what I heard, but\0\"The World\" is gonna shut down\0later this month.\0" },
};

ccEvMsgData pcMsg19_04[1] = {
    { 0, 0, "I heard that if you wander around\0here, you'll find a secret door,\0heh heh heh.\0" },
};

ccEvMsgData pcMsg19_25[2] = {
    { 0x1, 0, "You know the entrance to the\0dungeon of the mushroom fields?\0" },
    { 0, 0, "That thing is actually alive and\0you can sometimes get eaten by it!\0Heh heh heh." },
};

ccEvMsgData pcMsg19_26[2] = {
    { 0x1, 0, "Just between you and me, I'm not\0human. I'm researching earthlings\0with this game." },
    { 0, 0, "It's true! You guys are so\0distrustful. Heh heh heh.\0" },
};

ccEvMsgData pcMsg19_14[1] = {
    { 0, 0, "I heard that if you wander around\0here, you'll get more money, heh\0heh heh." },
};

ccEvMsgData pcMsg19_27[2] = {
    { 0x1, 0, "You know the field with the\0submerged giant? The one with\0moving fingers." },
    { 0, 0, "If you get too close, sometimes it\0will grab your Grunty and eat it!\0" },
};

ccEvMsgData pcMsg19_28[2] = {
    { 0x1, 0, "Get all of your female friends and\0go to \x83\xA6 Embarrassing Forbidden\0Virgin!" },
    { 0, 0, "There clothes become transparent\0there! Heh heh heh.\0" },
};

ccEvMsgData pcMsg19_24[1] = {
    { 0, 0, "I heard that if you wander around\0here, you're wasting your time,\0heh heh heh." },
};

ccEvMsgData pcMsg19_29[1] = {
    { 0, 0, "Put the cursor on your skill menu\0and input D, U, R, L, during battle\0to use Sabbath! Heh heh heh." },
};

ccEvMsgData pcMsg19_30[1] = {
    { 0, 0, "The virus corrupted the data and\0you can't save anymore! I'm down to\0level 1 again!" },
};

ccEvMsgData pcMsg19_05[1] = {
    { 0, 0, "I heard that if you wander around\0here, it raises your defense, heh\0heh heh." },
};

ccEvMsgData pcMsg19_31[2] = {
    { 0x1, 0, "The \"Key of the Twilight\" is at\0\x83\xB6 Wimpy Disappointing Paradise!\0" },
    { 0, 0, "Don't tell anyone! Heh heh heh!\0\0" },
};

ccEvMsgData pcMsg19_32[2] = {
    { 0x1, 0, "\"The World\" is a fake online\0game where everyone besides you is\0an NPC." },
    { 0, 0, "For instance, I only say the same\0thing over and over again, right?\0Heh heh heh." },
};

ccEvMsgData* pcMsg19[48] = {
    pcMsg19_00, pcMsg19_10, pcMsg19_20, pcMsg19_01, pcMsg19_11, pcMsg19_21, pcMsg19_02, pcMsg19_12, pcMsg19_22, pcMsg19_03, pcMsg19_13, pcMsg19_23,
    pcMsg19_04, pcMsg19_25, pcMsg19_26, pcMsg19_14, pcMsg19_27, pcMsg19_28, pcMsg19_24, pcMsg19_29, pcMsg19_30, pcMsg19_05, pcMsg19_31, pcMsg19_32,
    pcMsg19_01, pcMsg19_01, pcMsg19_01, pcMsg19_01, pcMsg19_01, pcMsg19_01, pcMsg19_01, pcMsg19_01, pcMsg19_01, pcMsg19_01, pcMsg19_01, pcMsg19_01,
    pcMsg19_01, pcMsg19_01, pcMsg19_01, pcMsg19_01, pcMsg19_01, pcMsg19_01, pcMsg19_01, pcMsg19_01, pcMsg19_01, pcMsg19_01, pcMsg19_01, pcMsg19_01,
};

ccEvMsgData pcMsg20_00[1] = {
    { 0x100, 0, "Hey, hey, hey, how're you doing?\0\0" },
};

ccEvMsgData pcMsg20_10[1] = {
    { 0, 0, "Hey, hey, hey, hey. You're buggin'\0me. Do you have to talk to me now?\0" },
};

ccEvMsgData pcMsg20_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg20_01[1] = {
    { 0, 0, "Hey, hey, hey, which do you like\0better, curry or ramen?\0" },
};

ccEvMsgData pcMsg20_11[1] = {
    { 0, 0, "Hey, hey, hey, hey! Do you prefer\0bread or rice?\0" },
};

ccEvMsgData pcMsg20_21[2] = {
    { 0x1, 0, "Heyheyheyheyheyheyheyhey\0Heyheyheyheyheyheyheyhey\0Heyheyheyheyheyheyheyhey" },
    { 0, 0, "So, how many times did I say,\0\"hey\"?\0" },
};

ccEvMsgData pcMsg20_02[1] = {
    { 0, 0, "Hey, hey, hey, have you seen a\0weird object in the sky?\0" },
};

ccEvMsgData pcMsg20_12[1] = {
    { 0, 0, "Hey, hey, hey, hey! Isn't there an\0annoying guy that keeps asking you\0stuff?" },
};

ccEvMsgData pcMsg20_22[1] = {
    { 0, 0, "Hey, hey, hey, hey! Do you like me\0or hate me?\0\0" },
};

ccEvMsgData pcMsg20_03[1] = {
    { 0, 0, "Hey, hey, hey, I heard a strange\0sound. Do you know anything\0about it?" },
};

ccEvMsgData pcMsg20_13[1] = {
    { 0, 0, "Hey, hey, hey, hey! Am I\0bothering you?\0" },
};

ccEvMsgData pcMsg20_23[1] = {
    { 0, 0, "Hey, hey, hey, hey! Or yo, yo, yo,\0yo! Which do you prefer?\0" },
};

ccEvMsgData pcMsg20_04[1] = {
    { 0, 0, "Hey, hey, hey, I haven't touched\0this game in ages and then got\0scolded for playing too much." },
};

ccEvMsgData pcMsg20_14[2] = {
    { 1, 0, "Hey, hey, hey...\0\0" },
    { 0, 0, "...wait, what did I want to ask?\0\0" },
};

ccEvMsgData pcMsg20_24[1] = {
    { 0, 0, "Hey, hey, hey, is it true that\0Japanese only eat sushi, and\0Americans only eat steak?" },
};

ccEvMsgData pcMsg20_05[1] = {
    { 0, 0, "Hey, hey, hey, have you ever had\0someone save over your data?\0" },
};

ccEvMsgData pcMsg20_15[1] = {
    { 0, 0, "Hey, hey, hey, have you ever had\0someone in your family eat the\0leftovers you wanted?" },
};

ccEvMsgData pcMsg20_25[1] = {
    { 0, 0, "Hey, hey, hey, is it true that the\0eye of the storm has 20/20 vision?\0" },
};

ccEvMsgData pcMsg20_06[1] = {
    { 0, 0, "Hey, hey, hey, do you know about\0the server crash?\0" },
};

ccEvMsgData pcMsg20_16[2] = {
    { 1, 0, "Hey, hey, hey, give me that! That!\0\0" },
    { 0, 0, "Oh, wait. I forgot what that was.\0\0" },
};

ccEvMsgData pcMsg20_26[1] = {
    { 0, 0, "Hey, hey, hey, forget about it. You\0don't seem too reliable!\0" },
};

ccEvMsgData pcMsg20_07[1] = {
    { 0, 0, "Hey, hey, hey, do you put soy sauce\0or hot sauce on fried foods?\0" },
};

ccEvMsgData pcMsg20_17[1] = {
    { 0, 0, "Hey, hey, hey, what do you want?\0\0" },
};

ccEvMsgData pcMsg20_27[2] = {
    { 1, 0, "Find Waldo!\0\0" },
    { 0, 0, "Hey, hey, hey, hey, hey, hey, hey,\0hey, hey, hey, hey, hey, hey, hey,\0hey, hey, hay, hey, hey, hey, hey." },
};

ccEvMsgData* pcMsg20[48] = {
    pcMsg20_00, pcMsg20_10, pcMsg20_20, pcMsg20_01, pcMsg20_11, pcMsg20_21, pcMsg20_02, pcMsg20_12, pcMsg20_22, pcMsg20_03, pcMsg20_13, pcMsg20_23,
    pcMsg20_04, pcMsg20_14, pcMsg20_24, pcMsg20_05, pcMsg20_15, pcMsg20_25, pcMsg20_06, pcMsg20_16, pcMsg20_26, pcMsg20_07, pcMsg20_17, pcMsg20_27,
    pcMsg20_01, pcMsg20_01, pcMsg20_01, pcMsg20_01, pcMsg20_01, pcMsg20_01, pcMsg20_01, pcMsg20_01, pcMsg20_01, pcMsg20_01, pcMsg20_01, pcMsg20_01,
    pcMsg20_01, pcMsg20_01, pcMsg20_01, pcMsg20_01, pcMsg20_01, pcMsg20_01, pcMsg20_01, pcMsg20_01, pcMsg20_01, pcMsg20_01, pcMsg20_01, pcMsg20_01,
};

ccEvMsgData pcMsg21_00[1] = {
    { 0x100, 0, "Um... Have we met?\0\0" },
};

ccEvMsgData pcMsg21_10[1] = {
    { 0, 0, "Um... who're you again? Your name's\0on the tip of my tongue. Oh well,\0I'll remember next time." },
};

ccEvMsgData pcMsg21_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg21_01[1] = {
    { 0, 0, "Killing weak enemies doesn't do\0much to your EXP.\0" },
};

ccEvMsgData pcMsg21_11[2] = {
    { 0x1, 0, "Sorry! I'm so forgetful these days.\0I'll remember; wait a sec.\0\0" },
    { 0, 0, "Wait, have we met in real life?\0\0" },
};

ccEvMsgData pcMsg21_21[2] = {
    { 0x1, 0, "My neck starts to hurt after\0playing the game too much. My mom\0tells me to quit." },
    { 0, 0, "But that just ain't gonna happen.\0\0" },
};

ccEvMsgData pcMsg21_02[1] = {
    { 0, 0, "You should check the Board often.\0\0" },
};

ccEvMsgData pcMsg21_12[2] = {
    { 0x1, 0, "Hey, you're Yoshida, right? I'm\0always like this. Don't take it\0personally, OK?\0" },
    { 0, 0, "Sorry about leaving you last time.\0...Say something.\0" },
};

ccEvMsgData pcMsg21_22[2] = {
    { 0x1, 0, "Wait a minute! Oh no, my back!! My\0back went out again!\0" },
    { 0, 0, "Man, this sucks...\0\0" },
};

ccEvMsgData pcMsg21_03[1] = {
    { 0, 0, "You should be friendly to players\0you want to form a party with.\0" },
};

ccEvMsgData pcMsg21_13[2] = {
    { 1, 0, "Hmmm... it may not be good to have\0too many friends... I can't\0remember who's who...." },
    { 0, 0, "Oh sorry. Just seems like you don't\0have many friends, you know?\0" },
};

ccEvMsgData pcMsg21_23[2] = {
    { 0x1, 0, "My back is just killing me these\0days. I hope I'm not sick or\0anything..." },
    { 0, 0, "I'd better be careful and take it\0easy...\0" },
};

ccEvMsgData pcMsg21_04[1] = {
    { 0, 0, "I heard they're going to open the\0servers besides \x83\xA9.\0" },
};

ccEvMsgData pcMsg21_28[2] = {
    { 0x1, 0, "Hey, great timing! You haven't paid\0me back that 3000GP I lent you the\0other day!" },
    { 0, 0, "What? It's not you? Hmm... I\0shouldn't have lent it to a guy. I\0can't remember guys' names." },
};

ccEvMsgData pcMsg21_29[2] = {
    { 0x1, 0, "I got a new car the other day! It's\0European! Yay!\0" },
    { 0, 0, "But the wheel is on the right side.\0You're supposed to drive on the\0left, right?" },
};

ccEvMsgData pcMsg21_14[1] = {
    { 0, 0, "I heard they're going to open the\0servers besides \x83\xA9.\0" },
};

ccEvMsgData pcMsg21_30[2] = {
    { 0x1, 0, "The only male characters that I\0remember are Balmung and Orga.\0\0" },
    { 0, 0, "What? That's not his name? Who\0cares. It doesn't matter.\0" },
};

ccEvMsgData pcMsg21_31[2] = {
    { 0x1, 0, "I was driving down the waterfront\0the other day with this girl I\0just met." },
    { 0, 0, "I was totally cool until we ran out\0of gas. She wasn't too happy\0about that." },
};

ccEvMsgData pcMsg21_06[1] = {
    { 0, 0, "I heard this game... is dangerous.\0\0" },
};

ccEvMsgData pcMsg21_16[2] = {
    { 1, 0, "I know! You're Nishikawa, right?\0Are you still buying those stupid\0trading cards?" },
    { 0, 0, "What? You're not Nishikawa? Oh, I\0mistook you for someone else the\0other day, too! Sorry, sorry!" },
};

ccEvMsgData pcMsg21_26[2] = {
    { 1, 0, "Sorry, I'm really bad at\0remembering people's faces. At the\0last reunion..." },
    { 0, 0, "...my teacher came up to me, and I\0said, \"Who the hell are you?\"\0Poor guy had a sad face." },
};

ccEvMsgData pcMsg21_07[1] = {
    { 0, 0, "I heard the game continues on even\0after you finish it.\0" },
};

ccEvMsgData pcMsg21_17[2] = {
    { 1, 0, "I'm getting really forgetful these\0days. I even forgot my real name.\0" },
    { 0, 0, "No, I'm serious. Who am I?\0\0" },
};

ccEvMsgData pcMsg21_27[2] = {
    { 1, 0, "I remember girls' names. Meg, Yuki,\0Shoko, Kana, Sayaka... I'm pretty\0sure I remember all of their names!" },
    { 0, 0, "Hey! You're Kaori's other\0character, right? You sound the\0same. What? No? Hmmm..." },
};

ccEvMsgData* pcMsg21[48] = {
    pcMsg21_00, pcMsg21_10, pcMsg21_20, pcMsg21_01, pcMsg21_11, pcMsg21_21, pcMsg21_02, pcMsg21_12, pcMsg21_22, pcMsg21_03, pcMsg21_13, pcMsg21_23,
    pcMsg21_04, pcMsg21_28, pcMsg21_29, pcMsg21_14, pcMsg21_30, pcMsg21_31, pcMsg21_06, pcMsg21_16, pcMsg21_26, pcMsg21_07, pcMsg21_17, pcMsg21_27,
    pcMsg21_01, pcMsg21_01, pcMsg21_01, pcMsg21_01, pcMsg21_01, pcMsg21_01, pcMsg21_01, pcMsg21_01, pcMsg21_01, pcMsg21_01, pcMsg21_01, pcMsg21_01,
    pcMsg21_01, pcMsg21_01, pcMsg21_01, pcMsg21_01, pcMsg21_01, pcMsg21_01, pcMsg21_01, pcMsg21_01, pcMsg21_01, pcMsg21_01, pcMsg21_01, pcMsg21_01,
};

ccEvMsgData pcMsg22_00[1] = {
    { 0x100, 0, "Yo, wanna know something?\0\0" },
};

ccEvMsgData pcMsg22_10[1] = {
    { 0, 0, "So, do you like the Hirami Insider?\0I'll have more the next time we\0meet up. How's that?" },
};

ccEvMsgData pcMsg22_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg22_01[1] = {
    { 0, 0, "The number of items you can carry\0is limited, so you should store\0them at the Elf's Haven." },
};

ccEvMsgData pcMsg22_11[1] = {
    { 0, 0, "If you wanna save money, you gotta\0sell off your items.\0" },
};

ccEvMsgData pcMsg22_21[1] = {
    { 0, 0, "Hirami says be careful of weird\0players on the field... Be aware of\0your surroundings." },
};

ccEvMsgData pcMsg22_02[2] = {
    { 0x1, 0, "If you change your equipment, your\0skills change as well.\0" },
    { 0, 0, "You should pay attention to skills\0and not parameters, when choosing\0new equipment." },
};

ccEvMsgData pcMsg22_12[1] = {
    { 0, 0, "I heard there's a rare item called,\0\"Hyakkidouran.\" What language is\0that? It's so cool." },
};

ccEvMsgData pcMsg22_22[2] = {
    { 0x1, 0, "Hirami thinks the PC named Wing is\0very weird. Hirami's advice? Stay\0away! FAR away." },
    { 0, 0, "I was also talking to Cima... This\0one was in a trance. Talk about two\0weirdos!\0" },
};

ccEvMsgData pcMsg22_03[1] = {
    { 0, 0, "I heard there's magic to summon a\0giant goblin.\0" },
};

ccEvMsgData pcMsg22_13[2] = {
    { 0x1, 0, "The Japanese version of \"The\0World\" is still Version 2.75.\0" },
    { 0, 0, "I guess patches for different\0countries take a while.\0" },
};

ccEvMsgData pcMsg22_23[2] = {
    { 0x1, 0, "According to Hirami's\0investigation, poison waves were\0extracted from Henako!" },
    { 0, 0, "Go figure.\0\0" },
};

ccEvMsgData pcMsg22_04[1] = {
    { 0, 0, "There are items called \"Books\"\0that can permanently raise your\0status." },
};

ccEvMsgData pcMsg22_28[2] = {
    { 0x1, 0, "There's a rare weapon called\0\"Gemini Soul\" somewhere.\0" },
    { 0, 0, "I'm assuming it's a Twin Blade\0weapon because of the \"Gemini.\"\0\0" },
};

ccEvMsgData pcMsg22_29[2] = {
    { 0x1, 0, "I don't want to lose to TASK as an\0informer!\0" },
    { 0, 0, "His information is all cheats and\0fakes! I want to tell the truth!\0" },
};

ccEvMsgData pcMsg22_30[1] = {
    { 0, 0, "There are adult Grunties with lousy\0items, and then there are ones with\0rare items." },
};

ccEvMsgData pcMsg22_31[2] = {
    { 0x1, 0, "I heard that the legendary item,\0\"Golden Grunty,\" actually exists!\0" },
    { 0, 0, "I wanted to keep it a secret, but\0as an informer, I have to tell\0people about it." },
};

ccEvMsgData pcMsg22_32[1] = {
    { 0, 0, "Bell is weird. I have this feeling\0that she's an actress or someone\0famous." },
};

ccEvMsgData pcMsg22_15[1];
ccEvMsgData pcMsg22_25[1];

ccEvMsgData pcMsg22_06[1] = {
    { 0, 0, "I heard there's an item called Lady\0Killers.\0" },
};

ccEvMsgData pcMsg22_16[1] = {
    { 0, 0, "I heard that if you collect a\0set of equipment, you can\0summon something! And it's cute!" },
};

ccEvMsgData pcMsg22_26[2] = {
    { 1, 0, "From my stand point, M-78 is a\0horrible liar.\0" },
    { 0, 0, "I almost believed that he was\0actually from another planet.\0" },
};

ccEvMsgData pcMsg22_07[1] = {
    { 0, 0, "The game creators are really\0grateful that you've played\0this far." },
};

ccEvMsgData pcMsg22_17[1] = {
    { 0, 0, "I heard that they are developing\0new job classes to change into!\0" },
};

ccEvMsgData pcMsg22_27[2] = {
    { 1, 0, "I heard that someone has a weapon\0to summon a \"Wounded Warrior.\"\0" },
    { 0, 0, "Apparently there's a big explosion.\0Scary, huh?\0" },
};

ccEvMsgData* pcMsg22[48] = {
    pcMsg22_00, pcMsg22_10, pcMsg22_20, pcMsg22_01, pcMsg22_11, pcMsg22_21, pcMsg22_02, pcMsg22_12, pcMsg22_22, pcMsg22_03, pcMsg22_13, pcMsg22_23,
    pcMsg22_04, pcMsg22_28, pcMsg22_29, pcMsg22_30, pcMsg22_31, pcMsg22_32, pcMsg22_06, pcMsg22_16, pcMsg22_26, pcMsg22_07, pcMsg22_17, pcMsg22_27,
    pcMsg22_01, pcMsg22_01, pcMsg22_01, pcMsg22_01, pcMsg22_01, pcMsg22_01, pcMsg22_01, pcMsg22_01, pcMsg22_01, pcMsg22_01, pcMsg22_01, pcMsg22_01,
    pcMsg22_01, pcMsg22_01, pcMsg22_01, pcMsg22_01, pcMsg22_01, pcMsg22_01, pcMsg22_01, pcMsg22_01, pcMsg22_01, pcMsg22_01, pcMsg22_01, pcMsg22_01,
};

ccEvMsgData pcMsg23_00[1] = {
    { 0x100, 0, "Oh yeah! Come on! Right on!\0\0" },
};

ccEvMsgData pcMsg23_10[1] = {
    { 0, 0, "Henako is tired... Henako has no\0more energy. Time for Henako to\0sleep. Good night, says Henako." },
};

ccEvMsgData pcMsg23_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg23_01[1] = {
    { 0, 0, "You're a fine gentleman. You got\0your hormones on? You're making\0me hot!" },
};

ccEvMsgData pcMsg23_11[1] = {
    { 0, 0, "I am Henako, the goddess of love!\0\0" },
};

ccEvMsgData pcMsg23_21[1] = {
    { 0, 0, "Lalalalalala Lalalalalala\0Lalalalalala\0" },
};

ccEvMsgData pcMsg23_02[1] = {
    { 0, 0, "I'm like, getting this strong aura\0from you.\0" },
};

ccEvMsgData pcMsg23_12[2] = {
    { 0x1, 0, "Let me place the Henako love beam\0upon those that are walking up\0that path." },
    { 0, 0, "See? Feel the love now?\0\0" },
};

ccEvMsgData pcMsg23_22[1] = {
    { 0, 0, "You! Identify yourself in 16\0characters or less.\0" },
};

ccEvMsgData pcMsg23_03[1] = {
    { 0, 0, "Like, I pay attention to those\0strange vibes, but you. You got\0something else." },
};

ccEvMsgData pcMsg23_13[2] = {
    { 0x1, 0, "Touch me and you'll be singed. I'm\0hot, hot, hot! I AM Henako\0Bomb 2002!" },
    { 0, 0, "Heeey!! Are you OK? Who would do\0such a thing?\0\0" },
};

ccEvMsgData pcMsg23_23[2] = {
    { 0x1, 0, "I'm so happy now!! Please meet\0Henako dad! \"So you're the\0boyfriend.\"" },
    { 0, 0, "Daddy, is it OK if we get married\0tonight? \"OK.\" Cooool!!!!\0Thanks, dad!" },
};

ccEvMsgData pcMsg23_04[1] = {
    { 0, 0, "Hey, you know what \x83\xA9 means? I\0think it has something to do with\0the cosmos!!" },
};

ccEvMsgData pcMsg23_28[2] = {
    { 0x1, 0, "Are you the patient? Your symptoms\0are bad, so I think we'll have to\0roll you to surgery!" },
    { 0, 0, "Crack open the chest! Your heart is\0so cute! Inject Henamin C! If you\0like Henako it's a success!" },
};

ccEvMsgData pcMsg23_29[2] = {
    { 0x1, 0, "Un duex trois? Oh no! My feet are\0giving way! Please hold me!\0" },
    { 0, 0, "You! You put something in my shoes!\0Now I can dance! Yeah!\0" },
};

ccEvMsgData pcMsg23_30[1] = {
    { 0, 0, "The last server crash was because\0of my built up vibes I tell you!\0You got that?" },
};

ccEvMsgData pcMsg23_31[2] = {
    { 0x1, 0, "Here you go! One fresh Henako! Have\0some love essence for spice!\0" },
    { 0, 0, "The ingredients are great! You can\0eat it as is!\0" },
};

ccEvMsgData pcMsg23_32[2] = {
    { 0x1, 0, "Toot toot! Henako Train is\0departing! Last stop, your heart!\0" },
    { 0, 0, "Don't catch it, and several people\0are going to die! Of course it's a\0train, so you'll die, too." },
};

ccEvMsgData pcMsg23_15[1];
ccEvMsgData pcMsg23_25[1];

ccEvMsgData pcMsg23_06[1] = {
    { 0, 0, "Hackers and rockers. Oh, they're\0both live and go for the drive!\0" },
};

ccEvMsgData pcMsg23_16[2] = {
    { 1, 0, "Henako Festival! Hey, you! Come on\0and dance!\0" },
    { 0, 0, "Henako Song! Hena~ Hena~ (beep!)\0Hena~ Song and Hena!\0" },
};

ccEvMsgData pcMsg23_26[2] = {
    { 1, 0, "Welcome to Henako 1 Grand Prix!\0Look at that nasty Henapin Curve!\0Is it a curse of Hena?!" },
    { 0, 0, "Oh no! Wake up! Wake up with a kiss\0from Henako!\0" },
};

ccEvMsgData pcMsg23_07[2] = {
    { 0x1, 0, "It seems the vibe went away and I'm\0a normal girl now.%9%A\0" },
    { 0, 0, "But without this vibe the aura of\0the cosmos is weakened and there's\0me that wants you! Kiss kiss!!" },
};

ccEvMsgData pcMsg23_17[2] = {
    { 0x1, 0, "Hey you! Come and get your fortune\0read by Henako!\0" },
    { 0, 0, "Do you see it? I see it! I saw you\0and Henako in love!\0" },
};

ccEvMsgData pcMsg23_27[2] = {
    { 0x1, 0, "Henamon get! Henapi (Level 5 bil.)\0Attacks: Hena Vibe, Hena Hold.\0" },
    { 0, 0, "I'll attack you with Hena Vibe and\0get you with Hena Hold!\0" },
};

ccEvMsgData* pcMsg23[48] = {
    pcMsg23_00, pcMsg23_10, pcMsg23_20, pcMsg23_01, pcMsg23_11, pcMsg23_21, pcMsg23_02, pcMsg23_12, pcMsg23_22, pcMsg23_03, pcMsg23_13, pcMsg23_23,
    pcMsg23_04, pcMsg23_28, pcMsg23_29, pcMsg23_30, pcMsg23_31, pcMsg23_32, pcMsg23_06, pcMsg23_16, pcMsg23_26, pcMsg23_07, pcMsg23_17, pcMsg23_27,
    pcMsg23_01, pcMsg23_01, pcMsg23_01, pcMsg23_01, pcMsg23_01, pcMsg23_01, pcMsg23_01, pcMsg23_01, pcMsg23_01, pcMsg23_01, pcMsg23_01, pcMsg23_01,
    pcMsg23_01, pcMsg23_01, pcMsg23_01, pcMsg23_01, pcMsg23_01, pcMsg23_01, pcMsg23_01, pcMsg23_01, pcMsg23_01, pcMsg23_01, pcMsg23_01, pcMsg23_01,
};

ccEvMsgData pcMsg24_00[1] = {
    { 0x100, 0, "..........\0...50RRY....\0I w45 7hinkin9 480u7 50M37hin9..." },
};

ccEvMsgData pcMsg24_10[1] = {
    { 0, 0, "HMM... Y0u kn0w wh47? c4n Y0u 134v3\0M3 410n3 f0R 4whi13? I C4n'7\0C0nC3n7R473 wi7h p30p13 4R0und." },
};

ccEvMsgData pcMsg24_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg24_01[1] = {
    { 0, 0, "How long have you been playing\0this game?\0" },
};

ccEvMsgData pcMsg24_11[1] = {
    { 0, 0, "What? What do you want?\0\0" },
};

ccEvMsgData pcMsg24_21[2] = {
    { 0x1, 0, "Uh... wait a sec... Um... uh...\0man, I forgot what I was going\0to say!" },
    { 0, 0, "Wait, don't talk to me now. I'll\0remember what I wanted to say. Just\0give me a sec." },
};

ccEvMsgData pcMsg24_02[1] = {
    { 0, 0, "I heard a really bad rumor about\0the game once... I hope it's just a\0rumor..." },
};

ccEvMsgData pcMsg24_12[1] = {
    { 0, 0, "You wanna know how to get items?\0It's not that hard. Use your head.\0" },
};

ccEvMsgData pcMsg24_22[2] = {
    { 0x1, 0, "Uh...wait a sec... Um... uh... man,\0I forgot what I was going to say!\0" },
    { 0, 0, "Oh yeah, now I remember! It's about\0the item. Uh... I think...\0\0" },
};

ccEvMsgData pcMsg24_03[1] = {
    { 0, 0, "That noise... It's...\0\0" },
};

ccEvMsgData pcMsg24_13[1] = {
    { 0, 0, "OK, I got it now. Geez, this game\0is really unstable.\0" },
};

ccEvMsgData pcMsg24_23[2] = {
    { 0x1, 0, "Oh, OK! I get it...\0\0" },
    { 0, 0, "But wait... No, can't be it...\0\0" },
};

ccEvMsgData pcMsg24_04[1] = {
    { 0, 0, "The server shutdown reopened...\0Hope it's only me...\0" },
};

ccEvMsgData pcMsg24_14[2] = {
    { 1, 0, "\x83\xA9 Server is opening without any\0real answers about the problems.\0" },
    { 0, 0, "I have this feeling they're hiding\0something from the users since the\0server went down." },
};

ccEvMsgData pcMsg24_24[2] = {
    { 1, 0, "I wrote my own opinion about the\0current problems on my site. Come\0and read it.\0" },
    { 0, 0, "The URL is http://www.big_a ...\0Huh? Oh, sorry, I was tripping for\0a moment, I'll tell you later." },
};

ccEvMsgData pcMsg24_05[1] = {
    { 0, 0, "The net is filled with rumors...\0But it still bothers me...\0" },
};

ccEvMsgData pcMsg24_15[2] = {
    { 1, 0, "Hmmm... I wonder...\0\0" },
    { 0, 0, "I get the feeling that they are\0opening new servers to hide the\0problems." },
};

ccEvMsgData pcMsg24_25[2] = {
    { 1, 0, "The website I told you about the\0other day is gone.\0" },
    { 0, 0, "I was using a free hosting site,\0but that went down. I guess things\0just don't go as you want." },
};

ccEvMsgData pcMsg24_06[1] = {
    { 0,
      0,
      "cc'5 4nn0unC3M3n7... i7 M4k35\0"
      "53n53... 8u7... i7 533M5 Ju57 700\0C0nv3ni3n7." },
};

ccEvMsgData pcMsg24_16[2] = {
    { 1,
      0,
      "cc c0Rp., h4Ck3R5, viRu535, 4nd\0\"7h3 W0R1d.\" 7h3R3'5 90774 83\0"
      "50M37hin9 480u7 7hi5 94M3!" },
    { 0, 0, "8u7 I d0n'7 kn0w wh47 7h47 i5!!!!11!\0\0" },
};

ccEvMsgData pcMsg24_26[2] = {
    { 1, 0, "Huh? Wh47 w45 i7? D4Mn i7, I'v3\0f0R90773n! c0M3 0n, wh47 w45 i7?\0" },
    { 0, 0, "0h Y34h! 70M0RR0w i5 wh3n 7h3 n3w\0ph0705 0f yuk4 4R3 C0Min9 0u7!!!1\0" },
};

ccEvMsgData pcMsg24_07[1] = {
    { 0, 0, "I'M 7hinkin9 0f wRi7in9 4\0n0nfiC7i0n n0v31 480u7 wh47\0h4pp3n3d in \"7h3 W0R1d.\"" },
};

ccEvMsgData pcMsg24_17[2] = {
    { 1, 0, "I'v3 R34Ch3d 4 C0nC1u5i0n 480u7 7h3\0C0M45 4nd 7h3 8u95.\0" },
    { 0,
      0,
      "I d0n'7 und3R574nd 7h3 d374i15 0f\0"
      "4nY 0f 7hi5!!!!!!111\0" },
};

ccEvMsgData pcMsg24_27[2] = {
    { 1, 0, "Huh? Wh47 w45 i7? D4Mn i7, I'v3\0f0R90773n! c0M3 0n, wh47 w45 i7?\0" },
    { 0, 0, "UMM... 0h, Y34h! 70d4Y i5 MY wif3'5\08iR7hd4Y! m4n, 5h3'd ki11 M3 if I\0f0R937 7h47!!11!!!1" },
};

ccEvMsgData* pcMsg24[48] = {
    pcMsg24_00, pcMsg24_10, pcMsg24_20, pcMsg24_01, pcMsg24_11, pcMsg24_21, pcMsg24_02, pcMsg24_12, pcMsg24_22, pcMsg24_03, pcMsg24_13, pcMsg24_23,
    pcMsg24_04, pcMsg24_14, pcMsg24_24, pcMsg24_05, pcMsg24_15, pcMsg24_25, pcMsg24_06, pcMsg24_16, pcMsg24_26, pcMsg24_07, pcMsg24_17, pcMsg24_27,
    pcMsg24_01, pcMsg24_01, pcMsg24_01, pcMsg24_01, pcMsg24_01, pcMsg24_01, pcMsg24_01, pcMsg24_01, pcMsg24_01, pcMsg24_01, pcMsg24_01, pcMsg24_01,
    pcMsg24_01, pcMsg24_01, pcMsg24_01, pcMsg24_01, pcMsg24_01, pcMsg24_01, pcMsg24_01, pcMsg24_01, pcMsg24_01, pcMsg24_01, pcMsg24_01, pcMsg24_01,
};

ccEvMsgData pcMsg25_00[1] = {
    { 0x100, 0, "Oh, hello there.\0\0" },
};

ccEvMsgData pcMsg25_10[2] = {
    { 0x1, 0, "Hey hey, could you not look at me\0with those puppy dog eyes?\0" },
    { 0, 0, "For what it's worth, I think\0geniuses are a little\0whacked... Haha." },
};

ccEvMsgData pcMsg25_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg25_01[1] = {
    { 0, 0, "I've played this game for a long\0time, but it's like the other RPGs.\0Is there a true RPG?" },
};

ccEvMsgData pcMsg25_11[2] = {
    { 0x1, 0, "Everyone likes stability. RPGs,\0society, everything is always\0the same." },
    { 0, 0, "That's how the people like it.\0\0" },
};

ccEvMsgData pcMsg25_21[1] = {
    { 0, 0, "It's too peaceful. So are we just\0going to live like this? Or are we\0going to live by our own rules?" },
};

ccEvMsgData pcMsg25_02[1] = {
    { 0, 0, "If nothing else happens in the\0game, I don't think I'll log in for\0a while. It's too bad..." },
};

ccEvMsgData pcMsg25_12[1] = {
    { 0, 0, "You don't need a revolution, but if\0you're afraid of change, then how\0are we to evolve and move forward?" },
};

ccEvMsgData pcMsg25_22[1] = {
    { 0, 0, "What do you believe in? I say, go\0with your instinct.\0" },
};

ccEvMsgData pcMsg25_03[1] = {
    { 0, 0, "I didn't know there was a hidden\0event like that! I guess it's a\0deeper game than I thought." },
};

ccEvMsgData pcMsg25_13[1] = {
    { 0, 0, "I think something will happen.\0Bloodshed will occur. Trust me. No\0pain, no gain." },
};

ccEvMsgData pcMsg25_23[1] = {
    { 0, 0, "Don't know if it's just a one time\0deal, or if it's the beginning of\0something big... who knows?" },
};

ccEvMsgData pcMsg25_04[1] = {
    { 0, 0, "Didn't know they added effects in\0case the server went down. I must\0reevaluate this game." },
};

ccEvMsgData pcMsg25_14[2] = {
    { 1, 0, "I'm thinking that the opening of\0the new server is a result of us\0winning. Am I wrong?" },
    { 0, 0, "But if that was the case, then what\0caused the server to go down in the\0first place?" },
};

ccEvMsgData pcMsg25_24[2] = {
    { 1, 0, "Those peace loving fools are\0screaming their heads off about\0recent events." },
    { 0, 0, "But this is the true form of an\0online game! The ALTIMIT myth is\0now destroyed!\0" },
};

ccEvMsgData pcMsg25_05[1] = {
    { 0, 0, "This is getting good. This is how\0an RPG should be!\0" },
};

ccEvMsgData pcMsg25_15[2] = {
    { 1, 0, "The repeated server crashes seem to\0be an ominous sign for \"The\0World.\"" },
    { 0, 0, "The saturated world is deleting\0everything back to zero! Ha ha ha\0ha ha! Interesting!" },
};

ccEvMsgData pcMsg25_25[2] = {
    { 1, 0, "The prelude to the destruction has\0started! Play the serenade of\0destruction!" },
    { 0, 0, "Destroy! Destroy everything!\0Destruction is the beginning of\0creation!" },
};

ccEvMsgData pcMsg25_06[1] = {
    { 0, 0, "This chaos is just what I have been\0waiting for. I'll take the\0initiative!" },
};

ccEvMsgData pcMsg25_16[1] = {
    { 0, 0, "Ha ha ha ha! This chaos is the\0prelude to the revolution! Take up\0arms! Listen to my voice!" },
};

ccEvMsgData pcMsg25_26[2] = {
    { 1, 0, "Man is a sinful being! The gods are\0returning everything to zero to\0create a new utopia!" },
    { 0, 0, "That is not bad!\0\0" },
};

ccEvMsgData pcMsg25_07[1] = {
    { 0, 0, "Dreams dashed... Hopes and ambition\0lost... No... I will recreate the\0chaos!!!" },
};

ccEvMsgData pcMsg25_17[2] = {
    { 1, 0, "People call me a rebel, and that\0may be true to those who are in the\0lukewarm water of peace." },
    { 0, 0, "However! No. No matter what I say,\0it will only sound as a yelping of\0the loser. I will leave now." },
};

ccEvMsgData pcMsg25_27[1] = {
    { 0, 0, "This world is a transient dream.\0However, time will pass, and\0history will be repeated!" },
};

ccEvMsgData* pcMsg25[48] = {
    pcMsg25_00, pcMsg25_10, pcMsg25_20, pcMsg25_01, pcMsg25_11, pcMsg25_21, pcMsg25_02, pcMsg25_12, pcMsg25_22, pcMsg25_03, pcMsg25_13, pcMsg25_23,
    pcMsg25_04, pcMsg25_14, pcMsg25_24, pcMsg25_05, pcMsg25_15, pcMsg25_25, pcMsg25_06, pcMsg25_16, pcMsg25_26, pcMsg25_07, pcMsg25_17, pcMsg25_27,
    pcMsg25_01, pcMsg25_01, pcMsg25_01, pcMsg25_01, pcMsg25_01, pcMsg25_01, pcMsg25_01, pcMsg25_01, pcMsg25_01, pcMsg25_01, pcMsg25_01, pcMsg25_01,
    pcMsg25_01, pcMsg25_01, pcMsg25_01, pcMsg25_01, pcMsg25_01, pcMsg25_01, pcMsg25_01, pcMsg25_01, pcMsg25_01, pcMsg25_01, pcMsg25_01, pcMsg25_01,
};

ccEvMsgData pcMsg26_00[1] = {
    { 0x100, 0, "You're a long ways off before you\0can talk to me!\0" },
};

ccEvMsgData pcMsg26_10[2] = {
    { 0x1, 0, "Are you still here?! What's your\0problem?! Don't you get it?!\0" },
    { 0, 0, "If you get it, then scram.\0\0" },
};

ccEvMsgData pcMsg26_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg26_01[1] = {
    { 0, 0, "Nothing but losers lately. Don't\0people know this game is too heavy\0for them?" },
};

ccEvMsgData pcMsg26_11[1] = {
    { 0, 0, "Everyone's preoccupied with Balmung\0or Orca. \"The World\" doesn't\0revolve around THEM." },
};

ccEvMsgData pcMsg26_21[1] = {
    { 0, 0, "Who do you think you're talking to!\0I'm sure you've heard of me...\0...Haven't you?!" },
};

ccEvMsgData pcMsg26_02[1] = {
    { 0, 0, "Hmm, am I the strongest right now?\0Haven't seen that annoying Orca\0lately..." },
};

ccEvMsgData pcMsg26_12[1] = {
    { 0, 0, "Hahaha! We're all pretty much\0equals.\0" },
};

ccEvMsgData pcMsg26_22[2] = {
    { 0x1, 0, "I've been playing since Balmung was\0a wee lad...\0" },
    { 0, 0, "Gotcha! Game characters don't\0\"grow up\" on screen. You should\0know that by now.\0" },
};

ccEvMsgData pcMsg26_03[1] = {
    { 0, 0, "It's getting interesting lately.\0Regular users were starting to\0bore me." },
};

ccEvMsgData pcMsg26_13[1] = {
    { 0, 0, "So what's the deal?\0\0" },
};

ccEvMsgData pcMsg26_23[1] = {
    { 0, 0, "Wing is no good, but really cute...\0Maternal instincts kick into high\0gear around him. I wanna" },
};

ccEvMsgData pcMsg26_04[1] = {
    { 0, 0, "Seems like \x83\xA9 server isn't normal.\0Well it just shows how strong I am.\0" },
};

ccEvMsgData pcMsg26_14[2] = {
    { 1, 0, "I've been using Wing these days to\0buy me items. It's not that bad.\0" },
    { 0, 0, "I just say something nice and he's\0happy. He's like a dog.\0" },
};

ccEvMsgData pcMsg26_24[2] = {
    { 1, 0, "Balmung acts all cool now, but the\0character he has is a special one\0that he got in an event." },
    { 0, 0, "His old body was so lame! You'd\0laugh if you saw it now.\0" },
};

ccEvMsgData pcMsg26_05[1] = {
    { 0, 0, "You wouldn't believe the monster I\0met the other day! Where did it\0come from?!" },
};

ccEvMsgData pcMsg26_15[2] = {
    { 1,
      0,
      "Wing is such an idiot! It takes him\0"
      "15 minutes just to bring me a\0Healing Potion!" },
    { 0, 0, "I almost died because of him! He\0came at the last minute, so I used\0him as bait to run." },
};

ccEvMsgData pcMsg26_25[2] = {
    { 1, 0, "It's getting freaky here with weird\0monsters and the servers crashing.\0" },
    { 0, 0, "But depending on how you look at\0it, it's getting interesting!\0\0" },
};

ccEvMsgData pcMsg26_06[1] = {
    { 0, 0, "Death and destruction! I will be\0the only one alive! Yes! Only me...\0hahahaha..." },
};

ccEvMsgData pcMsg26_16[2] = {
    { 1, 0, "You, dog! Bow down to me!\0\0" },
    { 0, 0, "Chaos and destruction surrounds me!\0This ecstasy is unbelievable!\0" },
};

ccEvMsgData pcMsg26_26[1] = {
    { 0, 0, "Sorry, but I don't have time to\0speak with a dog! Get out of my\0sight!" },
};

ccEvMsgData pcMsg26_07[1] = {
    { 0, 0, "It's not fun any more... It's back\0to the way it used to be...\0\0" },
};

ccEvMsgData pcMsg26_17[1] = {
    { 0, 0, "This is boring! It's back to the\0normal daily routine! Maybe I'll go\0make fun of Wing." },
};

ccEvMsgData pcMsg26_27[2] = {
    { 1, 0, "What? Do you want something from\0me? I'm bored right now, so I'll\0listen." },
    { 0, 0, "But if it's boring, it's going to\0cost you 50K! If it's good, 3K!\0" },
};

ccEvMsgData* pcMsg26[48] = {
    pcMsg26_00, pcMsg26_10, pcMsg26_20, pcMsg26_01, pcMsg26_11, pcMsg26_21, pcMsg26_02, pcMsg26_12, pcMsg26_22, pcMsg26_03, pcMsg26_13, pcMsg26_23,
    pcMsg26_04, pcMsg26_14, pcMsg26_24, pcMsg26_05, pcMsg26_15, pcMsg26_25, pcMsg26_06, pcMsg26_16, pcMsg26_26, pcMsg26_07, pcMsg26_17, pcMsg26_27,
    pcMsg26_01, pcMsg26_01, pcMsg26_01, pcMsg26_01, pcMsg26_01, pcMsg26_01, pcMsg26_01, pcMsg26_01, pcMsg26_01, pcMsg26_01, pcMsg26_01, pcMsg26_01,
    pcMsg26_01, pcMsg26_01, pcMsg26_01, pcMsg26_01, pcMsg26_01, pcMsg26_01, pcMsg26_01, pcMsg26_01, pcMsg26_01, pcMsg26_01, pcMsg26_01, pcMsg26_01,
};

ccEvMsgData pcMsg27_00[1] = {
    { 0x100, 0, "I'm doing just fine, thanks.\0\0" },
};

ccEvMsgData pcMsg27_10[1] = {
    { 0, 0, "What? Yes, can I help you?\0\0" },
};

ccEvMsgData pcMsg27_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg27_01[1] = {
    { 0, 0, "I just started playing, but I like\0it already, thanks.\0" },
};

ccEvMsgData pcMsg27_11[1] = {
    { 0, 0, "Correct. There are some scary\0enemies.\0" },
};

ccEvMsgData pcMsg27_21[1] = {
    { 0, 0, "I get mistaken a lot for a Cossack\0policeman.\0" },
};

ccEvMsgData pcMsg27_02[1] = {
    { 0, 0, "Think I finally got a feel for the\0game, thanks.\0" },
};

ccEvMsgData pcMsg27_12[1] = {
    { 0, 0, "Correct. I can't seem to get good\0weapons.\0" },
};

ccEvMsgData pcMsg27_22[1] = {
    { 0, 0, "Correct, I have no sense of\0direction, but that's what makes it\0exciting at the same time." },
};

ccEvMsgData pcMsg27_03[1] = {
    { 0, 0, "The server went down, but I didn't\0have any problems, thanks.\0" },
};

ccEvMsgData pcMsg27_13[2] = {
    { 0x1, 0, "The server crashing was OK, but\0lightning caused a blackout in our\0neighborhood." },
    { 0, 0, "Correct. I lost 6 hours worth of\0game data...\0" },
};

ccEvMsgData pcMsg27_23[1] = {
    { 0, 0, "I'm logging off soon. Gotta get up\0early.\0" },
};

ccEvMsgData pcMsg27_04[1] = {
    { 0, 0, "There's more adventure now that \x83\xA9\0has opened, thanks.\0" },
};

ccEvMsgData pcMsg27_14[1] = {
    { 0, 0, "CC Corp. has always been a company\0that brings users first, so I'm all\0for CC Corp.!" },
};

ccEvMsgData pcMsg27_24[1] = {
    { 0, 0, "I think I should stop using certain\0words. I sound like an idiot.\0" },
};

ccEvMsgData pcMsg27_05[1] = {
    { 0, 0, "There are a lot of server problems,\0but I know they will get fixed,\0thanks." },
};

ccEvMsgData pcMsg27_15[1] = {
    { 0, 0, "I was really into the game that CC\0Corp. put out where you catch cats.\0" },
};

ccEvMsgData pcMsg27_25[2] = {
    { 1, 0, "It's really hard to stop a habit.\0\0" },
    { 0, 0, "There, I'm doing it again. Damn it!\0\0" },
};

ccEvMsgData pcMsg27_06[1] = {
    { 0, 0, "Hackers... I'm worried... thanks.\0\0" },
};

ccEvMsgData pcMsg27_16[1] = {
    { 0, 0, "Where do hackers get their ability?\0I don't think they teach you how to\0do that in school." },
};

ccEvMsgData pcMsg27_26[1] = {
    { 0, 0, "My last name is not Watanabe or\0Okada or Jokura.\0" },
};

ccEvMsgData pcMsg27_07[1] = {
    { 0, 0, "It's back to normal, but I feel\0there's something different, thanks.\0" },
};

ccEvMsgData pcMsg27_17[2] = {
    { 1, 0, "Going for a run in the morning is\0a great way to start the day!\0" },
    { 0, 0, "The other day I ran into the girl\0that I have a crush on!\0" },
};

ccEvMsgData pcMsg27_27[1] = {
    { 0, 0, "I just got a new video card! The\0graphics are great!\0" },
};

ccEvMsgData* pcMsg27[48] = {
    pcMsg27_00, pcMsg27_10, pcMsg27_20, pcMsg27_01, pcMsg27_11, pcMsg27_21, pcMsg27_02, pcMsg27_12, pcMsg27_22, pcMsg27_03, pcMsg27_13, pcMsg27_23,
    pcMsg27_04, pcMsg27_14, pcMsg27_24, pcMsg27_05, pcMsg27_15, pcMsg27_25, pcMsg27_06, pcMsg27_16, pcMsg27_26, pcMsg27_07, pcMsg27_17, pcMsg27_27,
    pcMsg27_01, pcMsg27_01, pcMsg27_01, pcMsg27_01, pcMsg27_01, pcMsg27_01, pcMsg27_01, pcMsg27_01, pcMsg27_01, pcMsg27_01, pcMsg27_01, pcMsg27_01,
    pcMsg27_01, pcMsg27_01, pcMsg27_01, pcMsg27_01, pcMsg27_01, pcMsg27_01, pcMsg27_01, pcMsg27_01, pcMsg27_01, pcMsg27_01, pcMsg27_01, pcMsg27_01,
};

ccEvMsgData pcMsg28_00[1] = {
    { 0x100, 0, "A/S/L? ...Oh, hi, #0.\0\0" },
};

ccEvMsgData pcMsg28_10[2] = {
    { 0x1, 0, "After speaking with you, I yearn to\0do some research....\0" },
    { 0, 0, "That is all that is on my mind\0right now. I shall speak with you\0later." },
};

ccEvMsgData pcMsg28_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg28_01[1] = {
    { 0, 0, "This is my first online game, so I\0don't quite get it yet...\0" },
};

ccEvMsgData pcMsg28_11[1] = {
    { 0, 0, "I'm a bio major, so I'm basically\0computer illiterate.\0" },
};

ccEvMsgData pcMsg28_21[1] = {
    { 0, 0, "This is something that's been on my\0mind for a while. Why are there\0only 5 grades, from A-F?" },
};

ccEvMsgData pcMsg28_02[1] = {
    { 0, 0, "I hadn't used keywords until\0recently.\0" },
};

ccEvMsgData pcMsg28_12[2] = {
    { 0x1, 0, "Hmmm...I'm amazed at the\0evolutionary structure of the\0organisms in this world.\0" },
    { 0, 0, "How do monsters reproduce? I'd love\0to write a thesis on this topic.\0" },
};

ccEvMsgData pcMsg28_22[2] = {
    { 0x1, 0, "I've never talked to someone of the\0opposite sex since I've been\0studying my whole life." },
    { 0, 0, "This is embarrassing, but I hope\0this can lead to something in the\0future." },
};

ccEvMsgData pcMsg28_03[1] = {
    { 0, 0, "I was really shocked when the\0server crashed.\0" },
};

ccEvMsgData pcMsg28_13[2] = {
    { 0x1, 0, "How does a server crash? Is someone\0driving it or something? What\0happens?" },
    { 0, 0, "What?! That's not it?! How\0embarrassing! I really don't know\0anything." },
};

ccEvMsgData pcMsg28_23[2] = {
    { 0x1, 0, "What threw me off was that the girl\0I spoke to yesterday was actually\0a guy!" },
    { 0, 0, "This is too intense! What is the\0world coming to?! But this is why\0we conduct research." },
};

ccEvMsgData pcMsg28_28[1] = {
    { 0, 0, "I've haven't even gone into the \x83\xA9\0areas yet. The enemies sound\0stronger over there." },
};

ccEvMsgData pcMsg28_29[2] = {
    { 0x1, 0, "I guess a lot of people are playing\0in \x83\xA9 Server now.\0" },
    { 0, 0, "That's pretty funny. Oh, I just had\0this image of mass migration like\0the Ten Commandments." },
};

ccEvMsgData pcMsg28_30[1] = {
    { 0, 0, "I've heard that your grades go down\0when you play a game, but that's a\0total lie!" },
};

ccEvMsgData pcMsg28_31[1] = {
    { 0, 0, "I haven't even gone into the \x83\xA9\0areas yet. The enemies sound\0stronger over there." },
};

ccEvMsgData pcMsg28_32[2] = {
    { 0x1, 0, "I met a new monster the other day,\0but I got killed before I had time\0to observe it or experiment." },
    { 0, 0, "Very aggressive. But I'm sure if I\0approach it with love, it'll open\0up to me." },
};

ccEvMsgData pcMsg28_33[2] = {
    { 0x1, 0, "Small creatures never show their\0weakness, because it would mean\0death." },
    { 0, 0, "Noise and server crashes. \"The\0World\" is very honest. I hope it\0gets fixed soon." },
};

ccEvMsgData pcMsg28_06[1] = {
    { 0, 0, "Just a virus from a hacker has this\0much effect on the game?\0" },
};

ccEvMsgData pcMsg28_16[1] = {
    { 0, 0, "I major in Biology, so if it was a\0real virus, I'd have some knowledge,\0but this one is digital." },
};

ccEvMsgData pcMsg28_26[1] = {
    { 0, 0, "I heard from Henako that the\0hackers who are distributing the\0virus are also into soccer." },
};

ccEvMsgData pcMsg28_07[1] = {
    { 0, 0, "I wonder... What was going on...\0\0" },
};

ccEvMsgData pcMsg28_17[2] = {
    { 1, 0, "Have you heard of internet\0transvestites? I met one such\0person the other day." },
    { 0, 0, "I wonder if frustrations in real\0life are the cause of it. This\0would be interesting research." },
};

ccEvMsgData pcMsg28_27[2] = {
    { 1, 0, "I had Henako read my fortune, and\0she said that I will get married!\0" },
    { 0, 0, "I don't believe in unscientific\0matters such as fortunes, but I do\0hope it comes true." },
};

ccEvMsgData* pcMsg28[48] = {
    pcMsg28_00, pcMsg28_10, pcMsg28_20, pcMsg28_01, pcMsg28_11, pcMsg28_21, pcMsg28_02, pcMsg28_12, pcMsg28_22, pcMsg28_03, pcMsg28_13, pcMsg28_23,
    pcMsg28_28, pcMsg28_29, pcMsg28_30, pcMsg28_31, pcMsg28_32, pcMsg28_33, pcMsg28_06, pcMsg28_16, pcMsg28_26, pcMsg28_07, pcMsg28_17, pcMsg28_27,
    pcMsg28_01, pcMsg28_01, pcMsg28_01, pcMsg28_01, pcMsg28_01, pcMsg28_01, pcMsg28_01, pcMsg28_01, pcMsg28_01, pcMsg28_01, pcMsg28_01, pcMsg28_01,
    pcMsg28_01, pcMsg28_01, pcMsg28_01, pcMsg28_01, pcMsg28_01, pcMsg28_01, pcMsg28_01, pcMsg28_01, pcMsg28_01, pcMsg28_01, pcMsg28_01, pcMsg28_01,
};

ccEvMsgData pcMsg29_00[1] = {
    { 0x100, 0, "Hi there.\0\0" },
};

ccEvMsgData pcMsg29_10[2] = {
    { 0x1, 0, ".....................\0\0" },
    { 0, 0, "Sorry...! The server...i..s...\0do..wn...again...I'll...t...alk\0...to...you...la...ter." },
};

ccEvMsgData pcMsg29_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg29_01[1] = {
    { 0, 0, "I feel like I'm going to the same\0place over and over again...\0\0" },
};

ccEvMsgData pcMsg29_11[1] = {
    { 0, 0, "When I told Yuckey that I liked\0curry, she just said, \"Oh.\" What\0does that mean?" },
};

ccEvMsgData pcMsg29_21[1] = {
    { 0, 0, "When I told Yuckey that I liked\0bread, she just said, \"Oh.\" What\0does that mean?" },
};

ccEvMsgData pcMsg29_02[1] = {
    { 0, 0, "Do you know about the Zeit Statue\0on the Board? I'm really getting\0into it these days." },
};

ccEvMsgData pcMsg29_12[1] = {
    { 0, 0, "I got a great item! I'm soooo happy!\0\0" },
};

ccEvMsgData pcMsg29_22[1] = {
    { 0, 0, "I saw Balmung a while ago. I'd love\0to have those wings of his...\0" },
};

ccEvMsgData pcMsg29_03[1] = {
    { 0, 0, "So that's a server problem... I\0thought it was my computer...\0" },
};

ccEvMsgData pcMsg29_13[1] = {
    { 0, 0, "The server problem is scary, but my\0machine at home is acting up. I\0hope THAT doesn't crash!" },
};

ccEvMsgData pcMsg29_23[2] = {
    { 0x1, 0, "I heard Balmung can fly with those\0wings. Is that true?\0" },
    { 0, 0, "If so, I really envy him...\0\0" },
};

ccEvMsgData pcMsg29_04[1] = {
    { 0, 0, "Since they reopened the \x83\xA9 server,\0we might get more players.\0" },
};

ccEvMsgData pcMsg29_14[2] = {
    { 1, 0, "It's always night at \x83\xA9 Server's\0town. I hate the dark.\0" },
    { 0, 0, "I turn back immediately when I'm in\0a field at night time.\0" },
};

ccEvMsgData pcMsg29_24[1] = {
    { 0, 0, "I got into a car accident and my\0insurance had just expired. What\0should I do?" },
};

ccEvMsgData pcMsg29_05[1] = {
    { 0, 0, "The rare item I got went bye-bye\0when the server crashed :-(\0" },
};

ccEvMsgData pcMsg29_15[1] = {
    { 0, 0, "Isn't it a bad sign that the\0servers keep crashing?\0" },
};

ccEvMsgData pcMsg29_25[1] = {
    { 0, 0, "I was able to settle on the\0accident I had the other day. I'm\0so relieved." },
};

ccEvMsgData pcMsg29_06[1] = {
    { 0, 0, "Maybe it's not a good idea to be\0playing right now...\0" },
};

ccEvMsgData pcMsg29_16[1] = {
    { 0, 0, "This world is pretty broken up, but\0my machine is in bad shape as well.\0The HD is making noises." },
};

ccEvMsgData pcMsg29_26[1] = {
    { 0, 0, "I was trashing unwanted items, and\0trashed 84 Healing Potions by\0mistake." },
};

ccEvMsgData pcMsg29_07[1] = {
    { 0, 0, "All right. I'm gonna release\0everything I stored up till now and\0have fun!" },
};

ccEvMsgData pcMsg29_17[2] = {
    { 1, 0, "My HD is making weird sounds that\0sound like a song.\0" },
    { 0, 0, "Do you think there's something in\0there? I'm too afraid to open it up.\0" },
};

ccEvMsgData pcMsg29_27[2] = {
    { 1, 0, "I threw an item that my friend gave\0me into the Spring by mistake.\0" },
    { 0, 0, "It turned into a lame item. I don't\0know what to say to him.\0" },
};

ccEvMsgData* pcMsg29[48] = {
    pcMsg29_00, pcMsg29_10, pcMsg29_20, pcMsg29_01, pcMsg29_11, pcMsg29_21, pcMsg29_02, pcMsg29_12, pcMsg29_22, pcMsg29_03, pcMsg29_13, pcMsg29_23,
    pcMsg29_04, pcMsg29_14, pcMsg29_24, pcMsg29_05, pcMsg29_15, pcMsg29_25, pcMsg29_06, pcMsg29_16, pcMsg29_26, pcMsg29_07, pcMsg29_17, pcMsg29_27,
    pcMsg29_01, pcMsg29_01, pcMsg29_01, pcMsg29_01, pcMsg29_01, pcMsg29_01, pcMsg29_01, pcMsg29_01, pcMsg29_01, pcMsg29_01, pcMsg29_01, pcMsg29_01,
    pcMsg29_01, pcMsg29_01, pcMsg29_01, pcMsg29_01, pcMsg29_01, pcMsg29_01, pcMsg29_01, pcMsg29_01, pcMsg29_01, pcMsg29_01, pcMsg29_01, pcMsg29_01,
};

ccEvMsgData pcMsg30_00[1] = {
    { 0x100, 0, "How's it going?\0\0" },
};

ccEvMsgData pcMsg30_10[1] = {
    { 0, 0, "So... can I interest you in\0purchasing a cat ear book that I\0made? I think you'll like it." },
};

ccEvMsgData pcMsg30_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg30_01[1] = {
    { 0, 0, "They say there's a keyword that\0controls the difficulty of the\0area... I knew that." },
};

ccEvMsgData pcMsg30_11[1] = {
    { 0, 0, "Hey, I'm a pro when it comes to\0cats. I hope there's a bunch of 'em\0in \"The World.\"" },
};

ccEvMsgData pcMsg30_21[1] = {
    { 0, 0, "Group magazine! Cool! You can meet\0a lot of cool people through\0something like this." },
};

ccEvMsgData pcMsg30_02[1] = {
    { 0, 0, "They say there's a spring that will\0power up items... I knew that.\0" },
};

ccEvMsgData pcMsg30_12[1] = {
    { 0, 0, "Ain't there a cat player?! I wanna\0do that too... Do you know how?\0" },
};

ccEvMsgData pcMsg30_22[2] = {
    { 0x1, 0, "I work on the same magazine, but\0what he writes about is really\0racy, you know?\0" },
    { 0, 0, "Well, I really shouldn't be the one\0to talk... Hahaha.\0" },
};

ccEvMsgData pcMsg30_03[1] = {
    { 0, 0, "They say the good items are by the\0statue... I knew that.\0" },
};

ccEvMsgData pcMsg30_13[1] = {
    { 0, 0, "I'm a cat! A pro cat! Right, Beni?\0\0" },
};

ccEvMsgData pcMsg30_23[2] = {
    { 0x1, 0, "The deadline's close for the\0magazine. He'd better hurry with\0his script..." },
    { 0, 0, "Well, I need to finish my script\0too, so I'd better shut up and get\0to work." },
};

ccEvMsgData pcMsg30_04[1] = {
    { 0, 0, "They say there are better items\0in the un-opened servers...\0I knew that." },
};

ccEvMsgData pcMsg30_14[1] = {
    { 0, 0, "Teria and Alicia are so cute! They\0are both my type!\0" },
};

ccEvMsgData pcMsg30_24[2] = {
    { 1, 0, "I'm writing a fanfic, but I can't\0come up with any good story lines.\0" },
    { 0, 0, "The deadline is close. Do you have\0any interesting ideas?\0" },
};

ccEvMsgData pcMsg30_05[1] = {
    { 0, 0, "They say there are items you \0can only get by trading...\0I knew that." },
};

ccEvMsgData pcMsg30_15[1] = {
    { 0, 0, "Oboro is acting weird lately. I\0wonder if he's got someone he's\0interested in?" },
};

ccEvMsgData pcMsg30_25[2] = {
    { 1, 0, "Damn, I'm out of time. But Oboro\0hasn't sent anything either.\0" },
    { 0, 0, "I'll wait for him, but this always\0happens when I try to put together\0a fanfic.\0" },
};

ccEvMsgData pcMsg30_06[1] = {
    { 0, 0, "They say there are skills only\0from event related items...\0I knew that." },
};

ccEvMsgData pcMsg30_16[2] = {
    { 1, 0, "There's some guy hanging around my\0Alicia these days.\0" },
    { 0, 0, "I think I saw him somewhere...\0\0" },
};

ccEvMsgData pcMsg30_26[2] = {
    { 1, 0, "Damn it. I've lost my space. Where\0am I going to put it up?\0" },
    { 0, 0, "Oh well, I'll just go put it up at\0the... (message deleted)\0" },
};

ccEvMsgData pcMsg30_07[1] = {
    { 0, 0, "...You know... \"The World\" is\0okay, but I like the cat chasing\0game too..." },
};

ccEvMsgData pcMsg30_17[2] = {
    { 1, 0, "The guy that's been hanging around\0Alicia was Oboro. He needs to work\0if he's got time to stalk!" },
    { 0, 0, "I hope no on is bothering Teria.\0Maybe I'll go check. Hey, I'm not\0a stalker!" },
};

ccEvMsgData pcMsg30_27[2] = {
    { 1, 0, "Oboro didn't send it after all, so\0I put it up already. He needs to\0stop chasing Alicia." },
    { 0, 0, "Well, I'm not done yet either, but\0oh well. Wait a minute, whose site\0is this?" },
};

ccEvMsgData* pcMsg30[45] = {
    pcMsg30_00, pcMsg30_10, pcMsg30_20, pcMsg30_01, pcMsg30_11, pcMsg30_21, pcMsg30_02, pcMsg30_12, pcMsg30_22, pcMsg30_03, pcMsg30_13, pcMsg30_23,
    pcMsg30_04, pcMsg30_14, pcMsg30_24, pcMsg30_05, pcMsg30_15, pcMsg30_25, pcMsg30_06, pcMsg30_16, pcMsg30_26, pcMsg30_07, pcMsg30_17, pcMsg30_27,
    pcMsg30_01, pcMsg30_01, pcMsg30_01, pcMsg30_01, pcMsg30_01, pcMsg30_01, pcMsg30_01, pcMsg30_01, pcMsg30_01, pcMsg30_01, pcMsg30_01, pcMsg30_01,
    pcMsg30_01, pcMsg30_01, pcMsg30_01, pcMsg30_01, pcMsg30_01, pcMsg30_01, pcMsg30_01, pcMsg30_01, pcMsg30_01,
};

ccEvMsgData pcMsg31_00[1] = {
    { 0x100, 0, "My goal! Conquer 10 areas in\0one day!!\0" },
};

ccEvMsgData pcMsg31_10[2] = {
    { 0x1, 0, "Now I shall excuse myself since I\0am in the midst of writing a love\0letter to my beloved Alicia." },
    { 0, 0, "Please refrain from communicating\0my true feelings about her. 'Tis\0embarrassing." },
};

ccEvMsgData pcMsg31_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg31_01[1] = {
    { 0, 0, "I went to a slightly higher level\0area and got wiped out... I have a\0long ways to go." },
};

ccEvMsgData pcMsg31_11[1] = {
    { 0, 0, "Oooh, I get so excited when I visit\0cat web pages...\0" },
};

ccEvMsgData pcMsg31_21[2] = {
    { 0x1, 0, "I was given an assignment for the\0magazine, but it has become racy.\0'Tis OK, I hope..." },
    { 0, 0, "But if I send this, Mutsuki shall\0be furious. I shall use my ninja\0skills to tone it down a bit." },
};

ccEvMsgData pcMsg31_02[1] = {
    { 0, 0, "I've heard of a famous player\0called Orca. I wish I could play\0with him." },
};

ccEvMsgData pcMsg31_12[2] = {
    { 0x1, 0, "Oh, sometimes when I run into\0Alicia and Stare, I get butterflies\0in my stomach." },
    { 0, 0, "'Tis love, I believe.\0\0" },
};

ccEvMsgData pcMsg31_22[1] = {
    { 0, 0, "Hmm... my cat ear comics... I wish\0to have the famous Orca read\0through them...\0" },
};

ccEvMsgData pcMsg31_03[1] = {
    { 0, 0, "I lost my data when the server\0crashed.\0" },
};

ccEvMsgData pcMsg31_13[2] = {
    { 0x1, 0, "Hmmm, how I'd like to use my ninja\0skills to...\0" },
    { 0, 0, "Oh! You mustn't listen to this!\0\0" },
};

ccEvMsgData pcMsg31_23[2] = {
    { 0x1, 0, "Yes indeed! I can blame the late\0script on the server crashing!\0" },
    { 0, 0, "Only then, shall Mutsuki refrain\0from complaining.\0" },
};

ccEvMsgData pcMsg31_04[1] = {
    { 0, 0, "\x83\xA9 server opened so I'm going to\0play like there's no tomorrow.\0\0\0\0\0\0\0\0\0" },
};

ccEvMsgData pcMsg31_14[1] = {
    { 0, 0, "Lady Alicia...\0\0" },
};

ccEvMsgData pcMsg31_24[2] = {
    { 1, 0, "I totally forgot about the fanfic\0Mutsuki asked me about!\0" },
    { 0, 0, "Oh well. It's not the first time!\0You have to think positive!\0" },
};

ccEvMsgData pcMsg31_05[1] = {
    { 0, 0, "There seems to be quite a lot of\0server problems lately...\0" },
};

ccEvMsgData pcMsg31_15[2] = {
    { 1, 0, "I don't have the courage to ask her\0out, so I'm just going to watch her\0from a distance!" },
    { 0, 0, "If I use that ninja move she won't\0know, but... Oh, don't mind me.\0" },
};

ccEvMsgData pcMsg31_25[2] = {
    { 1, 0, "The deadline for Mutsuki's fanfic\0has completely passed by. That's\0not good." },
    { 0, 0, "I should just write something...\0but what should I write...\0" },
};

ccEvMsgData pcMsg31_06[1] = {
    { 0, 0, "These hackers are quite an\0inconvenience...\0" },
};

ccEvMsgData pcMsg31_16[1] = {
    { 0, 0, "It's my daily routine to watch\0Alicia from the shadows. My ninja\0powers conceal me!" },
};

ccEvMsgData pcMsg31_26[2] = {
    { 1, 0, "I was asked to write a fanfic for\0Mutsuki, but it's too personal!\0" },
    { 0, 0, "It's a love romance between me and\0Lady Alicia, but I think it's too\0risque to show it to other people." },
};

ccEvMsgData pcMsg31_07[1] = {
    { 0, 0, "I'm going to play with renewed\0spirits!!\0" },
};

ccEvMsgData pcMsg31_17[2] = {
    { 1, 0, "Mutsuki found out that I've been\0watching Alicia, and he told her!\0" },
    { 0, 0, "But Alicia just laughed and forgave\0me. Lady Alicia is my shining star!\0" },
};

ccEvMsgData pcMsg31_27[1] = {
    { 0, 0, "Well, I'm going to dinner and think\0about writing later.\0" },
};

ccEvMsgData* pcMsg31[48] = {
    pcMsg31_00, pcMsg31_10, pcMsg31_20, pcMsg31_01, pcMsg31_11, pcMsg31_21, pcMsg31_02, pcMsg31_12, pcMsg31_22, pcMsg31_03, pcMsg31_13, pcMsg31_23,
    pcMsg31_04, pcMsg31_14, pcMsg31_24, pcMsg31_05, pcMsg31_15, pcMsg31_25, pcMsg31_06, pcMsg31_16, pcMsg31_26, pcMsg31_07, pcMsg31_17, pcMsg31_27,
    pcMsg31_01, pcMsg31_01, pcMsg31_01, pcMsg31_01, pcMsg31_01, pcMsg31_01, pcMsg31_01, pcMsg31_01, pcMsg31_01, pcMsg31_01, pcMsg31_01, pcMsg31_01,
    pcMsg31_01, pcMsg31_01, pcMsg31_01, pcMsg31_01, pcMsg31_01, pcMsg31_01, pcMsg31_01, pcMsg31_01, pcMsg31_01, pcMsg31_01, pcMsg31_01, pcMsg31_01,
};

ccEvMsgData pcMsg32_00[1] = {
    { 0x100, 0, "Good afternoon! I'm Bell, a Twin\0Blade!\0" },
};

ccEvMsgData pcMsg32_10[1] = {
    { 0, 0, "You... don't know who I am, right?\0What? Uh... oh... um, nothing. I\0think I'm going to shut up now." },
};

ccEvMsgData pcMsg32_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg32_01[1] = {
    { 0, 0, "You just started playing? Me too!\0\0" },
};

ccEvMsgData pcMsg32_11[1] = {
    { 0, 0, "Do you watch a lot of TV? What do\0you think about those reality shows?\0" },
};

ccEvMsgData pcMsg32_21[1] = {
    { 0, 0, "I'm so busy I don't have time to\0Level UP. This sucks!\0" },
};

ccEvMsgData pcMsg32_02[1] = {
    { 0, 0, "Have you heard of Orca? He's a\0really famous player!\0" },
};

ccEvMsgData pcMsg32_12[2] = {
    { 0x1, 0, "Did you watch the one they did in\0Australia? That was so intense, man!\0" },
    { 0, 0, "I have to admit, I'm kinda addicted\0to those shows.\0" },
};

ccEvMsgData pcMsg32_22[2] = {
    { 0x1, 0, "When I'm too busy to play, someone\0else plays my character and levels\0up for me." },
    { 0, 0, "He's unemployed, so he has all the\0time in the world.\0" },
};

ccEvMsgData pcMsg32_03[1] = {
    { 0, 0, "There were lots of problems when\0the server crashed...\0" },
};

ccEvMsgData pcMsg32_13[1] = {
    { 0, 0, "The rocket session was a blast!\0Were you there?\0" },
};

ccEvMsgData pcMsg32_23[1] = {
    { 0, 0, "I heard they have trading cards for\0those reality shows... Who\0buys 'em?!" },
};

ccEvMsgData pcMsg32_04[1] = {
    { 0, 0, "\x83\xA9 server is finally open! Even if\0I don't have to go, it's exciting!\0" },
};

ccEvMsgData pcMsg32_14[2] = {
    { 1, 0, "Do you know what a figure is? It's\0basically a doll, but it's very\0detailed!" },
    { 0, 0, "Especially the female ones. I think\0it's sexual harassment.\0" },
};

ccEvMsgData pcMsg32_24[2] = {
    { 1, 0, "Carmina Gadelica reminds me of the\0set of \"Heaven's Gate\" that's on\0TV right now." },
    { 0, 0, "Where the main character first\0appears in... What? You haven't\0seen it?!" },
};

ccEvMsgData pcMsg32_05[1] = {
    { 0, 0, "After all that work leveling up,\0it's all wasted because of server\0problems!! I'm pissed off!!" },
};

ccEvMsgData pcMsg32_15[2] = {
    { 1, 0, "I just finished my work, so I can\0play for a while.\0" },
    { 0, 0, "I don't know when it's going to\0crash, so I have to save often.\0" },
};

ccEvMsgData pcMsg32_25[2] = {
    { 1, 0, "Celebrities get lots of mail, but\0some of them are really creepy.\0" },
    { 0, 0, "There was a long strand of hair the\0other day! That was really scary!\0" },
};

ccEvMsgData pcMsg32_06[1] = {
    { 0, 0, "Those hackers should stop causing\0problems and play with me!\0" },
};

ccEvMsgData pcMsg32_16[2] = {
    { 1, 0, "You know the group that Yuka is in?\0\0" },
    { 0, 0, "I heard that their manager likes\0really young girls! Oh, this is a\0secret, so don't tell anyone!" },
};

ccEvMsgData pcMsg32_26[2] = {
    { 1, 0, "I've been in the recording studio\0all day, so... I mean watching a\0band record, yeah!" },
    { 0, 0, "Anyway, you are going to buy Yuka's\0solo album, right?\0" },
};

ccEvMsgData pcMsg32_07[1] = {
    { 0, 0, "Now this is it! It's showtime!\0\0" },
};

ccEvMsgData pcMsg32_17[2] = {
    { 1, 0, "They just added a new girl to the\0group again! Yuka is much cuter!\0" },
    { 0, 0, "Right?\0\0" },
};

ccEvMsgData pcMsg32_27[2] = {
    { 1, 0, "Hey, I haven't told anyone, but you\0know, right Yuka?\0" },
    { 0, 0, "I'm... uh... nevermind. A girl\0needs some secrets. :)\0" },
};

ccEvMsgData* pcMsg32[48] = {
    pcMsg32_00, pcMsg32_10, pcMsg32_20, pcMsg32_01, pcMsg32_11, pcMsg32_21, pcMsg32_02, pcMsg32_12, pcMsg32_22, pcMsg32_03, pcMsg32_13, pcMsg32_23,
    pcMsg32_04, pcMsg32_14, pcMsg32_24, pcMsg32_05, pcMsg32_15, pcMsg32_25, pcMsg32_06, pcMsg32_16, pcMsg32_26, pcMsg32_07, pcMsg32_17, pcMsg32_27,
    pcMsg32_01, pcMsg32_01, pcMsg32_01, pcMsg32_01, pcMsg32_01, pcMsg32_01, pcMsg32_01, pcMsg32_01, pcMsg32_01, pcMsg32_01, pcMsg32_01, pcMsg32_01,
    pcMsg32_01, pcMsg32_01, pcMsg32_01, pcMsg32_01, pcMsg32_01, pcMsg32_01, pcMsg32_01, pcMsg32_01, pcMsg32_01, pcMsg32_01, pcMsg32_01, pcMsg32_01,
};

ccEvMsgData pcMsg33_00[1] = {
    { 0x100, 0, "Hah! The patrol today feels great!\0\0" },
};

ccEvMsgData pcMsg33_10[1] = {
    { 0, 0, "Yessir! Nothing else to report, sir!\0\0" },
};

ccEvMsgData pcMsg33_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg33_01[1] = {
    { 0, 0, "Hah! I've taken it upon myself to\0take patrols to make this game safe.\0" },
};

ccEvMsgData pcMsg33_11[1] = {
    { 0, 0, "Oi, I want to become strong like\0the Crimson Knights!\0" },
};

ccEvMsgData pcMsg33_21[1] = {
    { 0, 0, "Oi, I love to dance. You know, like\0Cossack dancing.\0" },
};

ccEvMsgData pcMsg33_02[1] = {
    { 0, 0, "Hah! My goal is to become a player\0like Orca!\0" },
};

ccEvMsgData pcMsg33_12[2] = {
    { 0x1, 0, "Oi, there's a weird player where\0I'm stationed... I never want to be\0like that.\0" },
    { 0, 0, "He really should learn a thing or\0two from Orca...\0\0\0\0\0\0" },
};

ccEvMsgData pcMsg33_22[2] = {
    { 0x1, 0, "Oi! What the?!\0\0" },
    { 0, 0, "There's a rock in my burger!!\0\0\0" },
};

ccEvMsgData pcMsg33_03[1] = {
    { 0, 0, "Hah! Even the server crashing can't\0keep me from my patrol...\0" },
};

ccEvMsgData pcMsg33_13[1] = {
    { 0, 0, "Oi, the server didn't crash in the\0meeting room. It crashed in \"The\0World.\"" },
};

ccEvMsgData pcMsg33_23[2] = {
    { 0x1, 0, "Oi! Cable modems are over the legal\0speed limit. All users will be\0arrested!" },
    { 0, 0, "I'm still using dial-up...\0\0" },
};

ccEvMsgData pcMsg33_04[1] = {
    { 0, 0, "Hah! I've expanded the patrol now\0that \x83\xA9 server is open.\0" },
};

ccEvMsgData pcMsg33_28[2] = {
    { 0x1, 0, "Hah! Carmina Gadelica is a city at\0night, so I must be more careful!\0" },
    { 0, 0, "Kids shouldn't play at night! And\0no drinks for adults either!\0\0" },
};

ccEvMsgData pcMsg33_29[2] = {
    { 0x1, 0, "Hah! I'm looking for individual in\0a sexual harassment case!\0" },
    { 0, 0, "The individual keeps talking about\0priestesses! If you find him,\0tell me!" },
};

ccEvMsgData pcMsg33_14[1] = {
    { 0, 0, "Hah! Are all the server problems a\0warning?\0" },
};

ccEvMsgData pcMsg33_30[2] = {
    { 0x1, 0, "Hah! I would love to arrest the one\0responsible for the server\0problems, but...\0" },
    { 0, 0, "I was unable to gain anything after\0three days of questionings. It is\0very disappointing." },
};

ccEvMsgData pcMsg33_31[2] = {
    { 0x1, 0, "Hah! I caught the individual that\0has been harassing others, and\0cancelled his account!" },
    { 0, 0, "Sexual harassment is a serious\0crime! You should be careful too\0" },
};

ccEvMsgData pcMsg33_24[1] = {
    { 0, 0, "Hah! I can't believe hackers were\0behind this!\0\0" },
};

ccEvMsgData pcMsg33_32[1] = {
    { 0, 0, "Back in the day... hah! I was just\0remembering the old days when I was\0on patrol!" },
};

ccEvMsgData pcMsg33_33[1] = {
    { 0, 0, "Hah! Yasu needs to get his act\0together! He has a family!\0" },
};

ccEvMsgData pcMsg33_07[1] = {
    { 0, 0, "Hah! Strange! The same old town\0appears to be different for some\0reason." },
};

ccEvMsgData pcMsg33_17[2] = {
    { 1, 0, "Hah! How's that! I've got belts in\0karate, judo, and kenpo.\0" },
    { 0, 0, "I'm a fighter!\0\0" },
};

ccEvMsgData pcMsg33_27[2] = {
    { 1, 0, "Hah! It's rather boring when\0nothing happens.\0" },
    { 0, 0, "You, do something. Then I can\0arrest you.\0" },
};

ccEvMsgData* pcMsg33[48] = {
    pcMsg33_00, pcMsg33_10, pcMsg33_20, pcMsg33_01, pcMsg33_11, pcMsg33_21, pcMsg33_02, pcMsg33_12, pcMsg33_22, pcMsg33_03, pcMsg33_13, pcMsg33_23,
    pcMsg33_04, pcMsg33_28, pcMsg33_29, pcMsg33_14, pcMsg33_30, pcMsg33_31, pcMsg33_24, pcMsg33_32, pcMsg33_33, pcMsg33_07, pcMsg33_17, pcMsg33_27,
    pcMsg33_01, pcMsg33_01, pcMsg33_01, pcMsg33_01, pcMsg33_01, pcMsg33_01, pcMsg33_01, pcMsg33_01, pcMsg33_01, pcMsg33_01, pcMsg33_01, pcMsg33_01,
    pcMsg33_01, pcMsg33_01, pcMsg33_01, pcMsg33_01, pcMsg33_01, pcMsg33_01, pcMsg33_01, pcMsg33_01, pcMsg33_01, pcMsg33_01, pcMsg33_01, pcMsg33_01,
};

ccEvMsgData pcMsg34_00[1] = {
    { 0x100, 0, "Yo! How are you?\0\0" },
};

ccEvMsgData pcMsg34_10[2] = {
    { 0x1, 0, "Hey, if I keep talking to you, my\0fans are gonna get rowdy, see. The\0rule is: 3 minutes per person." },
    { 0, 0, "I'm sure I'll have some free time\0in the future. Make an appointment\0with my secretary." },
};

ccEvMsgData pcMsg34_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg34_01[1] = {
    { 0, 0, "Yo, if you got any questions, just\0ask me.\0" },
};

ccEvMsgData pcMsg34_11[1] = {
    { 0, 0, "I may not seem like it, but I'm an\0idol in \"The World,\" see?\0" },
};

ccEvMsgData pcMsg34_21[1] = {
    { 0, 0, "Add 'see' to the end of your\0sentences and you can talk like\0me, see?" },
};

ccEvMsgData pcMsg34_02[1] = {
    { 0, 0, "Yo, Orca is famous, but not as much\0as me.\0" },
};

ccEvMsgData pcMsg34_12[1] = {
    { 0, 0, "Balmung is jealous of me 'cuz now I\0get all the attention, see?\0" },
};

ccEvMsgData pcMsg34_22[1] = {
    { 0, 0, "This is gonna spread like wildfire,\0see? It'll take over the\0nation, see?" },
};

ccEvMsgData pcMsg34_03[1] = {
    { 0, 0, "Yo, server problems are common in\0online games... Don't worry\0about it!" },
};

ccEvMsgData pcMsg34_13[1] = {
    { 0, 0, "Last week, there was an event\0called, \"Surround Alue.\" I'm so\0popular, see?" },
};

ccEvMsgData pcMsg34_23[1] = {
    { 0, 0, "You can say you knew the person who\0started this all, see?\0" },
};

ccEvMsgData pcMsg34_04[1] = {
    { 0, 0, "Yo, \x83\xA9 server is open! I'm gonna\0explore all day long!\0" },
};

ccEvMsgData pcMsg34_14[2] = {
    { 1, 0, "Alue is popular, so he doesn't have\0to do anything since his fans will\0bring money and items." },
    { 0, 0, "But I only talk, so my level is\0still very low.\0" },
};

ccEvMsgData pcMsg34_24[2] = {
    { 1, 0, "I'm sure some fans are trying to\0listen in on the conversation.\0" },
    { 0, 0, "Say anything negative and they'll\0come hunt you down in real life, so\0watch what you say." },
};

ccEvMsgData pcMsg34_05[1] = {
    { 0, 0, "Yo, there's too many server\0problems. Think I'm gonna stay\0low..." },
};

ccEvMsgData pcMsg34_15[1] = {
    { 0, 0, "Everyone wants to come with me, so\0it's not really fun going anywhere.\0" },
};

ccEvMsgData pcMsg34_25[1] = {
    { 0, 0, "There's some fanfics of me out\0there. They're good, except for the\0slashers. Don't like those." },
};

ccEvMsgData pcMsg34_06[1] = {
    { 0, 0, "Yo, I just hate hackers!!\0\0" },
};

ccEvMsgData pcMsg34_16[1] = {
    { 0, 0, "The hackers are jealous of me, so\0that's why they're doing this!\0" },
};

ccEvMsgData pcMsg34_26[2] = {
    { 1, 0, "Game 2 asked me to write a column\0for them. Being popular is okay I\0guess." },
    { 0, 0, "But Alue is the one that's popular\0and not the real me. Isn't that\0depressing?" },
};

ccEvMsgData pcMsg34_07[1] = {
    { 0, 0, "Yo, I get excited when I come to\0\"The World!\"\0" },
};

ccEvMsgData pcMsg34_17[2] = {
    { 1, 0, "I had a concert at Carmina Gadelica\0the other day.\0" },
    { 0, 0, "Ever since, my fans stopped\0gathering. I wonder why?\0" },
};

ccEvMsgData pcMsg34_27[2] = {
    { 1, 0, "I'm starting to act like Alue in\0real life.\0" },
    { 0, 0, "It's so embarrassing. I don't think\0I can go back to that store again.\0" },
};

ccEvMsgData* pcMsg34[48] = {
    pcMsg34_00, pcMsg34_10, pcMsg34_20, pcMsg34_01, pcMsg34_11, pcMsg34_21, pcMsg34_02, pcMsg34_12, pcMsg34_22, pcMsg34_03, pcMsg34_13, pcMsg34_23,
    pcMsg34_04, pcMsg34_14, pcMsg34_24, pcMsg34_05, pcMsg34_15, pcMsg34_25, pcMsg34_06, pcMsg34_16, pcMsg34_26, pcMsg34_07, pcMsg34_17, pcMsg34_27,
    pcMsg34_01, pcMsg34_01, pcMsg34_01, pcMsg34_01, pcMsg34_01, pcMsg34_01, pcMsg34_01, pcMsg34_01, pcMsg34_01, pcMsg34_01, pcMsg34_01, pcMsg34_01,
    pcMsg34_01, pcMsg34_01, pcMsg34_01, pcMsg34_01, pcMsg34_01, pcMsg34_01, pcMsg34_01, pcMsg34_01, pcMsg34_01, pcMsg34_01, pcMsg34_01, pcMsg34_01,
};

ccEvMsgData pcMsg35_00[1] = {
    { 0x100, 0, "Bonjour! I am Alpha Ichigoro!\0\0\0" },
};

ccEvMsgData pcMsg35_10[2] = {
    { 0x1, 0, "Ah... I don't understand what you\0say. I study what you say now.\0" },
    { 0, 0, "Talk to me later. I go study\0now. Bye.\0" },
};

ccEvMsgData pcMsg35_20[1] = {
    { 0x100, 0, "\0\0" },
};

ccEvMsgData pcMsg35_01[1] = {
    { 0, 0, "How are you? I am just wonderful!\0\0" },
};

ccEvMsgData pcMsg35_11[1] = {
    { 0, 0, "In Italy we have pasta every day!\0Breakfast, lunch, and dinner.\0Pasta, pasta. All day pasta." },
};

ccEvMsgData pcMsg35_21[2] = {
    { 0x1, 0, "I was born in Roma, but live in\0Tokyo. You know Sushi Co.?\0" },
    { 0, 0, "I like pasta rolls the best.\0\0" },
};

ccEvMsgData pcMsg35_02[1] = {
    { 0, 0, "Oh! Bravo! You're the one who was\0with Orca, non?\0" },
};

ccEvMsgData pcMsg35_12[1] = {
    { 0, 0, "Next time, you and Orca eat\0spaghetti I make, si?\0" },
};

ccEvMsgData pcMsg35_22[1] = {
    { 0, 0, "Sushi, mangia mangia.\0\0" },
};

ccEvMsgData pcMsg35_03[1] = {
    { 0, 0, "It's horrible! The server went\0down! I'm not going to stay long.\0" },
};

ccEvMsgData pcMsg35_13[2] = {
    { 0x1, 0, "I am homesick little bit... How do\0I say... Ah... OK. I am OK.\0\0" },
    { 0, 0, "I hope my parents OK too...\0\0" },
};

ccEvMsgData pcMsg35_23[1] = {
    { 0, 0, "I am OK, but server not OK. I eat\0sushi to be happy now. Peanut\0butter and jam sushi!" },
};

ccEvMsgData pcMsg35_04[1] = {
    { 0, 0, "Bravo! Bravissimo! \x83\xA9 server is\0open for business! My passion is\0burning new!" },
};

ccEvMsgData pcMsg35_14[2] = {
    { 1, 0, "Oh yeah! How's my lambada? Oh...\0it's a game, so you can't see it.\0" },
    { 0, 0, "I'm moving my hips since \x83\xA9 is\0open, amigo! It's tres bien!\0" },
};

ccEvMsgData pcMsg35_24[2] = {
    { 1, 0, "I had an epiphany! Sushi needs\0doubles and triples like ice\0cream, non?" },
    { 0, 0, "Avocado and eel on top of tuna!\0Very good!\0" },
};

ccEvMsgData pcMsg35_05[1] = {
    { 0, 0, "Lately, I am worried. I wonder if\0we can return to the good old days\0of \"The World\"..." },
};

ccEvMsgData pcMsg35_28[2] = {
    { 0x1, 0, "I was lambadaing and Cossak Leader\0told me to stop. Very sad.\0" },
    { 0, 0, "He also asked me if I had visa! Do\0you need visa in a game?\0" },
};

ccEvMsgData pcMsg35_29[2] = {
    { 0x1, 0, "Mama mia! I put sushi in pasta! It\0was tres bien, amigo!\0" },
    { 0, 0, "Cultural diversity! You should try\0it, friend!\0\0" },
};

ccEvMsgData pcMsg35_15[1] = {
    { 0, 0, "Lately, I am worried. I wonder if\0we can return to the good old days\0of \"The World\"..." },
};

ccEvMsgData pcMsg35_30[2] = {
    { 0x1, 0, "Me, I'm getting good at slangs!\0Listen, listen!\0" },
    { 0, 0, "You talkin' to me? Yeah you. You\0talkin' to me?\0" },
};

ccEvMsgData pcMsg35_31[2] = {
    { 0x1, 0, "Japanese really like tuna ne! Eat\0tuna with a heart of a koi!\0" },
    { 0, 0, "Which do you want to eat, tuna or\0koi? Japanese, very fish!\0" },
};

ccEvMsgData pcMsg35_07[1] = {
    { 0, 0, "Grazie to you!\0Grazie to ALL of you!\0" },
};

ccEvMsgData pcMsg35_17[2] = {
    { 1, 0, "Person called Alue was singing in\0Carmina Gadelica!\0" },
    { 0, 0, "He was bad. Very bad.\0\0" },
};

ccEvMsgData pcMsg35_27[2] = {
    { 1, 0, "Me country, Italy is great! Eat\0tomato, throw tomato, and dances\0with tomato!" },
    { 0, 0, "Yeah right! So, how was that?\0\0\0" },
};

ccEvMsgData* pcMsg35[48] = {
    pcMsg35_00, pcMsg35_10, pcMsg35_20, pcMsg35_01, pcMsg35_11, pcMsg35_21, pcMsg35_02, pcMsg35_12, pcMsg35_22, pcMsg35_03, pcMsg35_13, pcMsg35_23,
    pcMsg35_04, pcMsg35_14, pcMsg35_24, pcMsg35_05, pcMsg35_28, pcMsg35_29, pcMsg35_15, pcMsg35_30, pcMsg35_31, pcMsg35_07, pcMsg35_17, pcMsg35_27,
    pcMsg35_01, pcMsg35_01, pcMsg35_01, pcMsg35_01, pcMsg35_01, pcMsg35_01, pcMsg35_01, pcMsg35_01, pcMsg35_01, pcMsg35_01, pcMsg35_01, pcMsg35_01,
    pcMsg35_01, pcMsg35_01, pcMsg35_01, pcMsg35_01, pcMsg35_01, pcMsg35_01, pcMsg35_01, pcMsg35_01, pcMsg35_01, pcMsg35_01, pcMsg35_01, pcMsg35_01,
};

// Town players' messages
ccEvMsgData tpcMsg0_01[1] = {
    { 0x100, 0, "Do you want to trade?\0\0" },
};

ccEvMsgData* tpcMsg0[1] = { tpcMsg0_01 };

ccEvMsgData tpcMsg1_01[1] = {
    { 0x100, 0, "Do you want to trade?\0\0" },
};

ccEvMsgData* tpcMsg1[1] = { tpcMsg1_01 };

ccEvMsgData tpcMsg2_01[1] = {
    { 0x100, 0, "Do you want to trade?\0\0" },
};

ccEvMsgData* tpcMsg2[1] = { tpcMsg2_01 };

ccEvMsgData tpcMsg3_01[1] = {
    { 0x100, 0, "Do you want to trade?\0\0" },
};

ccEvMsgData* tpcMsg3[1] = { tpcMsg3_01 };

ccEvMsgData tpcMsg4_01[1] = {
    { 0x100, 0, "Do you want to trade?\0\0" },
};

ccEvMsgData* tpcMsg4[1] = { tpcMsg4_01 };

ccEvMsgData tpcMsg5_01[1] = {
    { 0x100, 0, "Do you want to trade?\0\0" },
};

ccEvMsgData* tpcMsg5[1] = { tpcMsg5_01 };

ccEvMsgData tpcMsg6_01[1] = {
    { 0x100, 0, "Do you want to trade?\0\0" },
};

ccEvMsgData* tpcMsg6[1] = { tpcMsg6_01 };

ccEvMsgData tpcMsg7_01[1] = {
    { 0x100, 0, "Do you want to trade?\0\0" },
};

ccEvMsgData* tpcMsg7[1] = { tpcMsg7_01 };

// Unused
ccEvMsgData tpcMsg8_01[1];
ccEvMsgData* tpcMsg8[1] = { tpcMsg8_01 };
ccEvMsgData tpcMsg9_01[1];
ccEvMsgData* tpcMsg9[1] = { tpcMsg9_01 };
ccEvMsgData tpcMsg10_01[1];
ccEvMsgData* tpcMsg10[1] = { tpcMsg10_01 };
ccEvMsgData tpcMsg11_01[1];
ccEvMsgData* tpcMsg11[1] = { tpcMsg11_01 };
ccEvMsgData tpcMsg12_01[1];
ccEvMsgData* tpcMsg12[1] = { tpcMsg12_01 };
ccEvMsgData tpcMsg13_01[1];
ccEvMsgData* tpcMsg13[1] = { tpcMsg13_01 };

ccEvMsgData spcMsg1_01[2] = {
    { 0x100, 0, "There's never a dull moment\0with you.\0" },
    { 0, 0, "I can't wait to see the power of\0the bracelet today.\0" },
};

ccEvMsgData spcMsg1_02[2] = {
    { 0x100, 0, "Zere z neve rad ull mom ant with u.\0\0" },
    { 0, 0, "Eye kant weight two C zap ower of\0zah brace let 2 dei.\0" },
};

ccEvMsgData* spcMsg1[15] = {
    spcMsg1_01, spcMsg1_02, spcMsg1_01, spcMsg1_01, spcMsg1_01, spcMsg1_01, spcMsg1_01, spcMsg1_01,
    spcMsg1_01, spcMsg1_01, spcMsg1_01, spcMsg1_01, spcMsg1_01, spcMsg1_01, spcMsg1_01,
};

ccEvMsgData spcMsg2_01[2] = {
    { 0x100, 0, "Yo! Got used to the game yet?\0\0\0" },
    { 0, 0, "Don't worry. I got your back!\0\0\0" },
};

ccEvMsgData* spcMsg2[15] = {
    spcMsg2_01, spcMsg2_01, spcMsg2_01, spcMsg2_01, spcMsg2_01, spcMsg2_01, spcMsg2_01, spcMsg2_01,
    spcMsg2_01, spcMsg2_01, spcMsg2_01, spcMsg2_01, spcMsg2_01, spcMsg2_01, spcMsg2_01,
};

ccEvMsgData spcMsg3_01[2] = {
    { 0x100, 0, "What, you got a problem?\0\0" },
    { 0, 0, "Don't wander too far ahead. You're\0weak, you know.\0" },
};

ccEvMsgData* spcMsg3[15] = {
    spcMsg3_01, spcMsg3_01, spcMsg3_01, spcMsg3_01, spcMsg3_01, spcMsg3_01, spcMsg3_01, spcMsg3_01,
    spcMsg3_01, spcMsg3_01, spcMsg3_01, spcMsg3_01, spcMsg3_01, spcMsg3_01, spcMsg3_01,
};

ccEvMsgData spcMsg4_01[2] = {
    { 0x100, 0, "Hey, what's wrong?\0\0" },
    { 0, 0, "If you got swords, give them to me,\0all right?\0\0" },
};

ccEvMsgData* spcMsg4[15] = {
    spcMsg4_01, spcMsg4_01, spcMsg4_01, spcMsg4_01, spcMsg4_01, spcMsg4_01, spcMsg4_01, spcMsg4_01,
    spcMsg4_01, spcMsg4_01, spcMsg4_01, spcMsg4_01, spcMsg4_01, spcMsg4_01, spcMsg4_01,
};

ccEvMsgData spcMsg5_01[2] = {
    { 0x100, 0, "Hi there! Want my autograph?\0\0" },
    { 0, 0, "Don't hate me because I'm beautiful.\0\0" },
};

ccEvMsgData* spcMsg5[15] = {
    spcMsg5_01, spcMsg5_01, spcMsg5_01, spcMsg5_01, spcMsg5_01, spcMsg5_01, spcMsg5_01, spcMsg5_01,
    spcMsg5_01, spcMsg5_01, spcMsg5_01, spcMsg5_01, spcMsg5_01, spcMsg5_01, spcMsg5_01,
};

ccEvMsgData spcMsg6_01[2] = {
    { 0x100, 0, "How are you faring?\0\0" },
    { 0, 0, "Be on guard even against weak\0enemies.\0\0" },
};

ccEvMsgData* spcMsg6[15] = {
    spcMsg6_01, spcMsg6_01, spcMsg6_01, spcMsg6_01, spcMsg6_01, spcMsg6_01, spcMsg6_01, spcMsg6_01,
    spcMsg6_01, spcMsg6_01, spcMsg6_01, spcMsg6_01, spcMsg6_01, spcMsg6_01, spcMsg6_01,
};

ccEvMsgData spcMsg7_01[2] = {
    { 0x100, 0, "...oh.\0\0" },
    { 0, 0, "I must become... stronger.\0\0" },
};

ccEvMsgData* spcMsg7[15] = {
    spcMsg7_01, spcMsg7_01, spcMsg7_01, spcMsg7_01, spcMsg7_01, spcMsg7_01, spcMsg7_01, spcMsg7_01,
    spcMsg7_01, spcMsg7_01, spcMsg7_01, spcMsg7_01, spcMsg7_01, spcMsg7_01, spcMsg7_01,
};

ccEvMsgData spcMsg8_01[2] = {
    { 0x100, 0, "Oh, he of fair eyes! Do you wish me\0to lend you my courage?\0" },
    { 0, 0, "Give me your rare items, and be\0rewarded with my gratitude!\0" },
};

ccEvMsgData* spcMsg8[16] = {
    spcMsg8_01, spcMsg8_01, spcMsg8_01, spcMsg8_01, spcMsg8_01, spcMsg8_01, spcMsg8_01, spcMsg8_01,
    spcMsg8_01, spcMsg8_01, spcMsg8_01, spcMsg8_01, spcMsg8_01, spcMsg8_01, spcMsg8_01, spcMsg8_01,
};

ccEvMsgData spcMsg9_01[2] = {
    { 0x100, 0, "Now then, what can I do for you?\0\0" },
    { 0, 0, "We could make a trade, if you like.\0\0" },
};

ccEvMsgData* spcMsg9[16] = {
    spcMsg9_01, spcMsg9_01, spcMsg9_01, spcMsg9_01, spcMsg9_01, spcMsg9_01, spcMsg9_01, spcMsg9_01,
    spcMsg9_01, spcMsg9_01, spcMsg9_01, spcMsg9_01, spcMsg9_01, spcMsg9_01, spcMsg9_01, spcMsg9_01,
};

ccEvMsgData spcMsg10_01[2] = {
    { 0x100, 0, "Yes, what is it?\0\0" },
    { 0, 0, "Aromatic Grass... have you\0found any?\0" },
};

ccEvMsgData* spcMsg10[16] = {
    spcMsg10_01, spcMsg10_01, spcMsg10_01, spcMsg10_01, spcMsg10_01, spcMsg10_01, spcMsg10_01, spcMsg10_01,
    spcMsg10_01, spcMsg10_01, spcMsg10_01, spcMsg10_01, spcMsg10_01, spcMsg10_01, spcMsg10_01, spcMsg10_01,
};

ccEvMsgData spcMsg11_01[2] = {
    { 0x100, 0, "Yes! Can I help you?\0\0" },
    { 0, 0, "I hope we can get a lot stronger!\0\0" },
};

ccEvMsgData* spcMsg11[16] = {
    spcMsg11_01, spcMsg11_01, spcMsg11_01, spcMsg11_01, spcMsg11_01, spcMsg11_01, spcMsg11_01, spcMsg11_01,
    spcMsg11_01, spcMsg11_01, spcMsg11_01, spcMsg11_01, spcMsg11_01, spcMsg11_01, spcMsg11_01, spcMsg11_01,
};

ccEvMsgData spcMsg12_01[2] = {
    { 0x100, 0, "Yeah, something wrong?\0\0" },
    { 0, 0, "Since we're here, I'll accept\0a gift.\0" },
};

ccEvMsgData* spcMsg12[16] = {
    spcMsg12_01, spcMsg12_01, spcMsg12_01, spcMsg12_01, spcMsg12_01, spcMsg12_01, spcMsg12_01, spcMsg12_01,
    spcMsg12_01, spcMsg12_01, spcMsg12_01, spcMsg12_01, spcMsg12_01, spcMsg12_01, spcMsg12_01, spcMsg12_01,
};

ccEvMsgData spcMsg13_01[2] = {
    { 0x100, 0, "What?\0\0\0" },
    { 0, 0, "I have nothing to say.\0\0" },
};

ccEvMsgData* spcMsg13[16] = {
    spcMsg13_01, spcMsg13_01, spcMsg13_01, spcMsg13_01, spcMsg13_01, spcMsg13_01, spcMsg13_01, spcMsg13_01,
    spcMsg13_01, spcMsg13_01, spcMsg13_01, spcMsg13_01, spcMsg13_01, spcMsg13_01, spcMsg13_01, spcMsg13_01,
};

ccEvMsgData spcMsg14_01[2] = {
    { 0x100, 0, "Yes, how may I help you?\0\0" },
    { 0, 0, "Because of you, I no longer\0get lost.\0" },
};

ccEvMsgData* spcMsg14[16] = {
    spcMsg14_01, spcMsg14_01, spcMsg14_01, spcMsg14_01, spcMsg14_01, spcMsg14_01, spcMsg14_01, spcMsg14_01,
    spcMsg14_01, spcMsg14_01, spcMsg14_01, spcMsg14_01, spcMsg14_01, spcMsg14_01, spcMsg14_01, spcMsg14_01,
};

ccEvMsgData spcMsg15_01[2] = {
    { 0x100, 0, "Yeah? What's up?\0\0" },
    { 0, 0, "What, you wanna trade something?\0Better not give me any junk!\0" },
};

ccEvMsgData* spcMsg15[16] = {
    spcMsg15_01, spcMsg15_01, spcMsg15_01, spcMsg15_01, spcMsg15_01, spcMsg15_01, spcMsg15_01, spcMsg15_01,
    spcMsg15_01, spcMsg15_01, spcMsg15_01, spcMsg15_01, spcMsg15_01, spcMsg15_01, spcMsg15_01, spcMsg15_01,
};

ccEvMsgData spcMsg16_01[2] = {
    { 0x100, 0, "Ha ha ha :) This is so exciting! ;D\0\0" },
    { 0, 0, "What now? You want to trade?\0\0" },
};

ccEvMsgData* spcMsg16[16] = {
    spcMsg16_01, spcMsg16_01, spcMsg16_01, spcMsg16_01, spcMsg16_01, spcMsg16_01, spcMsg16_01, spcMsg16_01,
    spcMsg16_01, spcMsg16_01, spcMsg16_01, spcMsg16_01, spcMsg16_01, spcMsg16_01, spcMsg16_01, spcMsg16_01,
};

ccEvMsgData spcMsg17_01[2] = {
    { 0x100, 0, "Can I help you?\0\0" },
    { 0, 0, "This is a nice change of pace.\0\0" },
};

ccEvMsgData* spcMsg17[16] = {
    spcMsg17_01, spcMsg17_01, spcMsg17_01, spcMsg17_01, spcMsg17_01, spcMsg17_01, spcMsg17_01, spcMsg17_01,
    spcMsg17_01, spcMsg17_01, spcMsg17_01, spcMsg17_01, spcMsg17_01, spcMsg17_01, spcMsg17_01, spcMsg17_01,
};

ccEvMsgData spcMsg18_01[2] = {
    { 0x100, 0, "What do you want?\0\0" },
    { 0, 0, "There's nothing to talk about...\0\0" },
};

ccEvMsgData* spcMsg18[16] = {
    spcMsg18_01, spcMsg18_01, spcMsg18_01, spcMsg18_01, spcMsg18_01, spcMsg18_01, spcMsg18_01, spcMsg18_01,
    spcMsg18_01, spcMsg18_01, spcMsg18_01, spcMsg18_01, spcMsg18_01, spcMsg18_01, spcMsg18_01, spcMsg18_01,
};

ccEvMsgData spcMsg19_01[2] = {
    { 0x100, 0, "What is it?\0\0" },
    { 0, 0, "There is a path in the direction\0you desire - I'm sure.\0" },
};

ccEvMsgData* spcMsg19[16] = {
    spcMsg19_01, spcMsg19_01, spcMsg19_01, spcMsg19_01, spcMsg19_01, spcMsg19_01, spcMsg19_01, spcMsg19_01,
    spcMsg19_01, spcMsg19_01, spcMsg19_01, spcMsg19_01, spcMsg19_01, spcMsg19_01, spcMsg19_01, spcMsg19_01,
};

ccEvMsgData spcMsg20_01[2] = {
    { 0x100, 0, "y0u'11 94in fR0M M3.\0\0" },
    { 0, 0, "137'5 90 70 7h3 dun930n~\0\0" },
};

ccEvMsgData* spcMsg20[16] = {
    spcMsg20_01, spcMsg20_01, spcMsg20_01, spcMsg20_01, spcMsg20_01, spcMsg20_01, spcMsg20_01, spcMsg20_01,
    spcMsg20_01, spcMsg20_01, spcMsg20_01, spcMsg20_01, spcMsg20_01, spcMsg20_01, spcMsg20_01, spcMsg20_01,
};

ccEvMsgData** spcMsgTbl[21] = {
    0,        spcMsg1,  spcMsg2,  spcMsg3,  spcMsg4,  spcMsg5,  spcMsg6,  spcMsg7,  spcMsg8,  spcMsg9,  spcMsg10,
    spcMsg11, spcMsg12, spcMsg13, spcMsg14, spcMsg15, spcMsg16, spcMsg17, spcMsg18, spcMsg19, spcMsg20,
};

ccEvMsgData spcMsgPartyIn10_1 = { 0x100, 0, "Right, let's go.\0\0" };

ccEvMsgData spcMsgPartyIn10_2 = { 0x100, 0, "OK!\0\0" };

ccEvMsgData spcMsgPartyIn10_3 = { 0x100, 0, "Oh all right... Keep your pants on!\0\0" };

ccEvMsgData spcMsgPartyIn10_4 = { 0x100, 0, "Oh, it's you. Wait just a minute.\0\0" };

ccEvMsgData spcMsgPartyIn10_5 = { 0x100, 0, "You want to play with me, huh?\0Great! I'll be right there!\0" };

ccEvMsgData spcMsgPartyIn10_6 = { 0x100, 0, "I'll handle it!\0\0\0\0\0\0\0\0\0" };

ccEvMsgData spcMsgPartyIn10_7 = { 0x100, 0, "...I'm coming.\0\0" };

ccEvMsgData spcMsgPartyIn10_8 = { 0x100, 0, "Hark! He of fair eyes! Let us join\0in an adventure!\0" };

ccEvMsgData spcMsgPartyIn10_9 = { 0x100, 0, "Why hello there. Give me just a\0moment. I'll be right there.\0" };

ccEvMsgData spcMsgPartyIn10_10 = { 0x100, 0, "Um... okay.\0\0" };

ccEvMsgData spcMsgPartyIn10_11 = { 0x100, 0, "Thank you for choosing me! I will do\0my best!\0" };

ccEvMsgData spcMsgPartyIn10_12 = { 0x100, 0, "Thanks for inviting me. Today I'll\0make a fortune!\0" };

ccEvMsgData spcMsgPartyIn10_13 = { 0x100, 0, "It's you... I'm on my way.\0\0" };

ccEvMsgData spcMsgPartyIn10_14 = { 0x100, 0, "Thank you so very much for inviting\0me today.\0" };

ccEvMsgData spcMsgPartyIn10_15 = { 0x100, 0, "OK, here I come!\0\0" };

ccEvMsgData spcMsgPartyIn10_16 = { 0x100, 0, "Alrighty, I'm coming!\0\0" };

ccEvMsgData spcMsgPartyIn10_17 = { 0x100, 0, "Let's have some fun.\0\0" };

ccEvMsgData spcMsgPartyIn10_18 = { 0x100, 0, "...Yeah, I can go today... I\0think...\0" };

ccEvMsgData spcMsgPartyIn10_19 = { 0x100, 0, "Let's see... is there something I\0may be able to help you with?\0" };

ccEvMsgData spcMsgPartyIn10_20 = { 0x100, 0, "h3y! I'11 b3 Ri9h7 7h3R3. 137'5\0p14Y.\0" };

ccEvMsgData* spcMsgPartyIn10[21] = {
    0,
    &spcMsgPartyIn10_1,
    &spcMsgPartyIn10_2,
    &spcMsgPartyIn10_3,
    &spcMsgPartyIn10_4,
    &spcMsgPartyIn10_5,
    &spcMsgPartyIn10_6,
    &spcMsgPartyIn10_7,
    &spcMsgPartyIn10_8,
    &spcMsgPartyIn10_9,
    &spcMsgPartyIn10_10,
    &spcMsgPartyIn10_11,
    &spcMsgPartyIn10_12,
    &spcMsgPartyIn10_13,
    &spcMsgPartyIn10_14,
    &spcMsgPartyIn10_15,
    &spcMsgPartyIn10_16,
    &spcMsgPartyIn10_17,
    &spcMsgPartyIn10_18,
    &spcMsgPartyIn10_19,
    &spcMsgPartyIn10_20,
};

ccEvMsgData spcMsgPartyIn11_1 = { 0x100, 0, "Light, rhet Z goh.\0\0" };

ccEvMsgData* spcMsgPartyIn11[21] = {
    0,
    &spcMsgPartyIn11_1,
    &spcMsgPartyIn10_2,
    &spcMsgPartyIn10_3,
    &spcMsgPartyIn10_4,
    &spcMsgPartyIn10_5,
    &spcMsgPartyIn10_6,
    &spcMsgPartyIn10_7,
    &spcMsgPartyIn10_8,
    &spcMsgPartyIn10_9,
    &spcMsgPartyIn10_10,
    &spcMsgPartyIn10_11,
    &spcMsgPartyIn10_12,
    &spcMsgPartyIn10_13,
    &spcMsgPartyIn10_14,
    &spcMsgPartyIn10_15,
    &spcMsgPartyIn10_16,
    &spcMsgPartyIn10_17,
    &spcMsgPartyIn10_18,
    &spcMsgPartyIn10_19,
    &spcMsgPartyIn10_20,
};

ccEvMsgData spcMsgPartyIn20_1 = { 0x100, 0, "Oh?\0Changed your mind?\0" };

ccEvMsgData spcMsgPartyIn20_2 = { 0x100, 0, "I knew it, I knew it.\0You're lost without me, right?\0" };

ccEvMsgData spcMsgPartyIn20_3 = { 0x100, 0, "Hey, make up your damn mind,\0will ya?\0" };

ccEvMsgData spcMsgPartyIn20_4 = { 0x100, 0, "What?\0Need me after all?\0" };

ccEvMsgData spcMsgPartyIn20_5 = { 0x100, 0, "Yeah, yeah!\0I'm game any time!\0\0" };

ccEvMsgData spcMsgPartyIn20_6 = { 0x100, 0, "Have you changed your mind?\0Well... I will not object.\0\0" };

ccEvMsgData spcMsgPartyIn20_7 = { 0x100, 0, "...Again?\0\0" };

ccEvMsgData spcMsgPartyIn20_8 = { 0x100, 0, "So, you need me after all!\0Yes, of course!\0" };

ccEvMsgData spcMsgPartyIn20_9 = { 0x100, 0, "Change in plans?\0Be sure about your decisions.\0\0" };

ccEvMsgData spcMsgPartyIn20_10 = { 0x100, 0, "Oh? We're going again?\0Well, I don't mind...\0" };

ccEvMsgData spcMsgPartyIn20_11 = { 0x100, 0, "Yes! I understand!\0Let's do our best!\0" };

ccEvMsgData spcMsgPartyIn20_12 = { 0x100, 0, "Huh? Going again?\0Fine by me.\0" };

ccEvMsgData spcMsgPartyIn20_13 = { 0x100, 0, "We're going again?\0...All right.\0" };

ccEvMsgData spcMsgPartyIn20_14 = { 0x100, 0, "Once again then?\0It would be my pleasure.\0" };

ccEvMsgData spcMsgPartyIn20_15 = { 0x100, 0, "What?\0Scared to go without me, huh?\0" };

ccEvMsgData spcMsgPartyIn20_16 = { 0x100, 0, "Hm? Another adventure? Oh good!\0I wanted to play more!\0" };

ccEvMsgData spcMsgPartyIn20_17 = { 0x100, 0, "Oh?\0You still need me?\0\0" };

ccEvMsgData spcMsgPartyIn20_18 = { 0x100, 0, "You're a pest.\0\0" };

ccEvMsgData spcMsgPartyIn20_19 = { 0x100, 0, "So we are going? Understood.\0\0" };

ccEvMsgData spcMsgPartyIn20_20 = { 0x100, 0, "u 4in'7 90nn4 1iv3 10n9 if\0uR ind3Ci5iv3.\0" };

ccEvMsgData* spcMsgPartyIn20[21] = {
    0,
    &spcMsgPartyIn20_1,
    &spcMsgPartyIn20_2,
    &spcMsgPartyIn20_3,
    &spcMsgPartyIn20_4,
    &spcMsgPartyIn20_5,
    &spcMsgPartyIn20_6,
    &spcMsgPartyIn20_7,
    &spcMsgPartyIn20_8,
    &spcMsgPartyIn20_9,
    &spcMsgPartyIn20_10,
    &spcMsgPartyIn20_11,
    &spcMsgPartyIn20_12,
    &spcMsgPartyIn20_13,
    &spcMsgPartyIn20_14,
    &spcMsgPartyIn20_15,
    &spcMsgPartyIn20_16,
    &spcMsgPartyIn20_17,
    &spcMsgPartyIn20_18,
    &spcMsgPartyIn20_19,
    &spcMsgPartyIn20_20,
};

ccEvMsgData spcMsgPartyIn21_1 = { 0x100, 0, "O?\0Chain ged Ure maind?\0" };

ccEvMsgData* spcMsgPartyIn21[21] = {
    0,
    &spcMsgPartyIn21_1,
    &spcMsgPartyIn20_2,
    &spcMsgPartyIn20_3,
    &spcMsgPartyIn20_4,
    &spcMsgPartyIn20_5,
    &spcMsgPartyIn20_6,
    &spcMsgPartyIn20_7,
    &spcMsgPartyIn20_8,
    &spcMsgPartyIn20_9,
    &spcMsgPartyIn20_10,
    &spcMsgPartyIn20_11,
    &spcMsgPartyIn20_12,
    &spcMsgPartyIn20_13,
    &spcMsgPartyIn20_14,
    &spcMsgPartyIn20_15,
    &spcMsgPartyIn20_16,
    &spcMsgPartyIn20_17,
    &spcMsgPartyIn20_18,
    &spcMsgPartyIn20_19,
    &spcMsgPartyIn20_20,
};

ccEvMsgData spcMsgPartyOut10_1 = { 0x100, 0, "Today's been fun.\0Until next time... perhaps.\0" };

ccEvMsgData spcMsgPartyOut10_2 = { 0x100, 0, "Later! Don't be late for school!\0\0" };

ccEvMsgData spcMsgPartyOut10_3 = { 0x100, 0, "Later! Maybe I'll go with you again\0sometime.\0" };

ccEvMsgData spcMsgPartyOut10_4 = { 0x100, 0, "Thanks for everything. See ya soon!\0\0" };

ccEvMsgData spcMsgPartyOut10_5 = { 0x100, 0, "See ya! Let's do this again!\0\0" };

ccEvMsgData spcMsgPartyOut10_6 = { 0x100, 0, "Call me again if you need my help.\0Farewell!\0" };

ccEvMsgData spcMsgPartyOut10_7 = { 0x100, 0, "...Farewell.\0\0" };

ccEvMsgData spcMsgPartyOut10_8 = { 0x100, 0, "A splendid adventure! Farewell, he\0of fair eyes!\0" };

ccEvMsgData spcMsgPartyOut10_9 = { 0x100, 0, "Quite a worthwhile adventure. Do\0invite me again.\0" };

ccEvMsgData spcMsgPartyOut10_10 = { 0x100, 0, "Thanks for today. Okay then, bye...\0\0" };

ccEvMsgData spcMsgPartyOut10_11 = { 0x100, 0, "Thank you very much! Please invite\0me again!\0" };

ccEvMsgData spcMsgPartyOut10_12 = { 0x100, 0, "Hmm, didn't make much money... Next\0time let's get rich!\0" };

ccEvMsgData spcMsgPartyOut10_13 = { 0x100, 0, "Hmph! Right then. Farewell.\0\0" };

ccEvMsgData spcMsgPartyOut10_14 = { 0x100, 0, "Thank you for today. Take care.\0\0" };

ccEvMsgData spcMsgPartyOut10_15 = { 0x100, 0, "So long! Call me ASAP when you go\0again!\0" };

ccEvMsgData spcMsgPartyOut10_16 = { 0x100, 0, "Bye now. Today was lots of fun. :)\0\0" };

ccEvMsgData spcMsgPartyOut10_17 = { 0x100, 0, "Well, see you soon.\0\0\0\0\0" };

ccEvMsgData spcMsgPartyOut10_18 = { 0x100, 0, "Can I go now?\0\0\0" };

ccEvMsgData spcMsgPartyOut10_19 = { 0x100, 0, "It was a very fulfilling journey.\0Let's meet again.\0" };

ccEvMsgData spcMsgPartyOut10_20 = { 0x100, 0, "W4i7 f0R 7h3 n3x7 C411, 0K?\08Y3-8Y3!\0" };

ccEvMsgData* spcMsgPartyOut10[21] = {
    0,
    &spcMsgPartyOut10_1,
    &spcMsgPartyOut10_2,
    &spcMsgPartyOut10_3,
    &spcMsgPartyOut10_4,
    &spcMsgPartyOut10_5,
    &spcMsgPartyOut10_6,
    &spcMsgPartyOut10_7,
    &spcMsgPartyOut10_8,
    &spcMsgPartyOut10_9,
    &spcMsgPartyOut10_10,
    &spcMsgPartyOut10_11,
    &spcMsgPartyOut10_12,
    &spcMsgPartyOut10_13,
    &spcMsgPartyOut10_14,
    &spcMsgPartyOut10_15,
    &spcMsgPartyOut10_16,
    &spcMsgPartyOut10_17,
    &spcMsgPartyOut10_18,
    &spcMsgPartyOut10_19,
    &spcMsgPartyOut10_20,
};

ccEvMsgData spcMsgPartyOut11_1 = { 0x100, 0, "2 dates bee nn phun.\0An till next thyme... perhaps.\0" };

ccEvMsgData* spcMsgPartyOut11[21] = {
    0,
    &spcMsgPartyOut11_1,
    &spcMsgPartyOut10_2,
    &spcMsgPartyOut10_3,
    &spcMsgPartyOut10_4,
    &spcMsgPartyOut10_5,
    &spcMsgPartyOut10_6,
    &spcMsgPartyOut10_7,
    &spcMsgPartyOut10_8,
    &spcMsgPartyOut10_9,
    &spcMsgPartyOut10_10,
    &spcMsgPartyOut10_11,
    &spcMsgPartyOut10_12,
    &spcMsgPartyOut10_13,
    &spcMsgPartyOut10_14,
    &spcMsgPartyOut10_15,
    &spcMsgPartyOut10_16,
    &spcMsgPartyOut10_17,
    &spcMsgPartyOut10_18,
    &spcMsgPartyOut10_19,
    &spcMsgPartyOut10_20,
};

ccEvMsgData spcMsgPresent10_1[5] = {
    { 0x100, 0, "Hmmm... So, what is this thing?\0\0" },
    { 0x100, 0, "Thanks! I'll gladly accept this.\0\0" },
    { 0x100, 0, "Thanks! You sure are a nice person.\0\0" },
    { 0x100, 0, "It's as if you know just what\0I need.\0" },
    { 0x100, 0, "Thank you... I feel sort of\0embarrassed thanking you like this.\0" },
};

ccEvMsgData spcMsgPresent10_2[5] = {
    { 0x100, 0, "Well... Sure, I'll take it.\0\0" },
    { 0x100, 0, "Dude thanks! I'll take it!\0\0" },
    { 0x100, 0, "Pretty generous of you. This is a\0really cool item. Thanks!\0" },
    { 0x100, 0, "Wow, what luck! Just what I\0needed man.\0" },
    { 0x100, 0, "You sure I can have this? Damn!\0Thanks man!\0" },
};

ccEvMsgData spcMsgPresent10_3[5] = {
    { 0x100, 0, "Yeah, right. What am I supposed to\0do with this?!\0" },
    { 0x100, 0, "If you're givin' it away, I'll\0take it.\0" },
    { 0x100, 0, "Really... You're a hell of a guy.\0\0" },
    { 0x100, 0, "You damn fool! There's no way I\0could repay you for this.\0" },
    { 0x100, 0, "Damn... I guess I gotta say it...\0Th - thanks...\0" },
};

ccEvMsgData spcMsgPresent10_4[5] = {
    { 0x100, 0, "I guess I'll take it... It's a\0piece of junk though...\0\0" },
    { 0x100, 0, "Hey, thanks!\0\0" },
    { 0x100, 0, "Thanks. I'll make use of it.\0\0" },
    { 0x100, 0, "Whoa, now this I can use. Thanks!\0\0" },
    { 0x100, 0, "I wish I could show my gratitude a\0bit better... Thanks a lot.\0\0" },
};

ccEvMsgData spcMsgPresent10_5[5] = {
    { 0x100, 0, "Hey, wait a sec! What am I gonna\0use this for?\0\0" },
    { 0x100, 0, "OK! I'll take it!\0\0" },
    { 0x100, 0, "Hey thanks. These come in pretty\0handy.\0" },
    { 0x100, 0, "Awesome! This isn't cheap you know!\0Thanks a lot!\0" },
    { 0x100, 0, "Oooooh! Awesome! I totally wanted\0this! I'll... repay you later!\0" },
};

ccEvMsgData spcMsgPresent10_6[5] = {
    { 0x100, 0, "...All right. I'll take it.\0\0" },
    { 0x100, 0, "Hm, thank you.\0\0" },
    { 0x100, 0, "Thank you! I will accept this.\0\0" },
    { 0x100, 0, "Thank you for such a rare item. I\0will use it with great care.\0\0" },
    { 0x100, 0, "An expensive item like this?! Thank\0you. I will accept this as a symbol\0of our friendship." },
};

ccEvMsgData spcMsgPresent10_7[5] = {
    { 0x100, 0, "Hmm...\0\0" },
    { 0x100, 0, "Thank you.\0\0" },
    { 0x100, 0, "My thanks to you.\0\0" },
    { 0x100, 0, "My thanks. I'm very grateful.\0\0\0" },
    { 0x100, 0, "Thank you... I'll never forget\0this day.\0" },
};

ccEvMsgData spcMsgPresent10_8[5] = {
    { 0x100, 0, "I may find a use for this item\0one day...\0" },
    { 0x100, 0, "Oh, thank you, he of fair eyes!\0\0" },
    { 0x100, 0, "My thanks, he of fair eyes! Your\0kindness touches me!\0" },
    { 0x100, 0, "How splendid! My thanks to you. You\0are the greatest of friends!!\0" },
    { 0x100, 0, "Woah, such a delicious item! You\0are certainly the ultimate friend!!\0" },
};

ccEvMsgData spcMsgPresent10_9[5] = {
    { 0x100, 0, "Understood. I'll take this for now.\0\0" },
    { 0x100, 0, "Thank you. I'm sure it will prove\0useful.\0" },
    { 0x100, 0, "Not a bad item. I'll make effective\0use of it.\0\0" },
    { 0x100, 0, "Quite an item here! I can only be\0in admiration of your generosity.\0" },
    { 0x100, 0, "This is... an incredible item!\0Thank you! I will definitely\0repay you." },
};

ccEvMsgData spcMsgPresent10_10[5] = {
    { 0x100, 0, "I... uh... um... Thanks.\0\0" },
    { 0x100, 0, "Uh... you mean I can have this?\0Thank you.\0" },
    { 0x100, 0, "I can really have this for free?\0Thank you very much.\0" },
    { 0x100, 0, "Oh wow! Such a fine item... Thank\0you so very much.\0" },
    { 0x100, 0, "Thank you... I'm so happy. I... I\0don't usually get presents from\0people." },
};

ccEvMsgData spcMsgPresent10_11[5] = {
    { 0x100, 0, "Oh, thank you very much.\0\0" },
    { 0x100, 0, "Thank you very much! I'll do\0my best!\0" },
    { 0x100, 0, "How thoughtful of you! Thank you\0very much!\0" },
    { 0x100, 0, "Such a precious item... I can\0really have this? Thank you so\0very much." },
    { 0x100, 0, "What a wonderful item! Thank you\0very much! I'll cherish it forever!\0" },
};

ccEvMsgData spcMsgPresent10_12[5] = {
    { 0x100, 0, "Hmm? If you're offering, I'll\0take it.\0" },
    { 0x100, 0, "Oh thanks. I'll take it.\0\0" },
    { 0x100, 0, "Good timing! I was just looking for\0one of these.\0" },
    { 0x100, 0, "Gee thanks. You sure it's okay to\0take such a nice item?\0" },
    { 0x100, 0, "Oh wow! Really gorgeous item here!\0Thanks a million!\0" },
};

ccEvMsgData spcMsgPresent10_13[5] = {
    { 0x100, 0, "Hmph! I'll take it.\0\0" },
    { 0x100, 0, "Got it! I'll make use of it!\0\0" },
    { 0x100, 0, "Pretty good item. Should come in\0handy.\0" },
    { 0x100, 0, "An expensive item. My thanks.\0\0\0" },
    { 0x100, 0, "Hm, a marvelous item! I accept your\0sincerity along with this gift.\0" },
};

ccEvMsgData spcMsgPresent10_14[5] = {
    { 0x100, 0, "Thank you very much.\0\0" },
    { 0x100, 0, "Thank you very much! I'll treasure\0this always.\0" },
    { 0x100, 0, "Thank you very much. I'm very happy!\0\0" },
    { 0x100, 0, "A wonderful gift! Thank you very\0much! I will cherish it!\0" },
    { 0x100, 0, "Such a wonderful gift! Thank you so\0very much. You've made me so happy!\0" },
};

ccEvMsgData spcMsgPresent10_15[5] = {
    { 0x100, 0, "Huh? What item is this?\0\0" },
    { 0x100, 0, "Yeah, I'll take it. Thanks.\0\0" },
    { 0x100, 0, "Hey, you read my mind. This is just\0what I wanted.\0" },
    { 0x100, 0, "Wow, how nice of you. I'm keeping\0this one.\0" },
    { 0x100, 0, "You sure I can really have this? I,\0uh... um... Thank you.\0" },
};

ccEvMsgData spcMsgPresent10_16[5] = {
    { 0x100, 0, "Hmmm... :/ I'm not sure what it is,\0but I'll take it I guess.\0" },
    { 0x100, 0, "Thanks! I'll take it. :)\0\0" },
    { 0x100, 0, "Oh, wow! Thanks! Heh heh, lucky\0for me ;)\0" },
    { 0x100, 0, "Oh boy! I totally wanted this one!\0Thanks a lot! :D\0" },
    { 0x100, 0, "No way! You're giving me this?\0Yaaaaay! :* One more for the\0collection!" },
};

ccEvMsgData spcMsgPresent10_17[5] = {
    { 0x100, 0, "You may want to be a bit more\0considerate, when giving a gift.\0\0" },
    { 0x100, 0, "Such a cute gift.\0\0" },
    { 0x100, 0, "Thank you. I'll accept this.\0\0" },
    { 0x100, 0, "My! Such an expensive item. Why,\0thank you.\0" },
    { 0x100, 0, "Are you expecting something in\0return for this precious item? I\0wonder..." },
};

ccEvMsgData spcMsgPresent10_18[5] = {
    { 0x100, 0, "I don't want it.\0\0" },          { 0x100, 0, "It doesn't matter...\0\0\0\0" }, { 0x100, 0, "Hmm... thanks.\0\0" },
    { 0x100, 0, "Can I... really use this?\0\0" }, { 0x100, 0, "Um... I am grateful to you.\0\0" },
};

ccEvMsgData spcMsgPresent10_19[5] = {
    { 0x100, 0, "Do not worry about me.\0\0" },
    { 0x100, 0, "I understand. I will use it.\0\0" },
    { 0x100, 0, "Thank you very much. I will\0cherish it.\0" },
    { 0x100, 0, "A magnificent item like this... I\0will not forget this day.\0" },
    { 0x100, 0, "I'm sorry... I don't know how to\0convey my feelings of gratitude.\0" },
};

ccEvMsgData spcMsgPresent10_20[5] = {
    { 0x100, 0, "ch34p.\0\0" },
    { 0x100, 0, "0K, I'11 u53 i7.\0\0" },
    { 0x100, 0, "7h47'5 pR377Y 900d.\0\0" },
    { 0x100, 0, "I d0n'7 h473 7h47.\0\0" },
    { 0x100, 0, "W0w! ...uR R3411Y 93n3R0u5.\0\0" },
};

ccEvMsgData* spcMsgPresent10[21] = {
    0,
    spcMsgPresent10_1,
    spcMsgPresent10_2,
    spcMsgPresent10_3,
    spcMsgPresent10_4,
    spcMsgPresent10_5,
    spcMsgPresent10_6,
    spcMsgPresent10_7,
    spcMsgPresent10_8,
    spcMsgPresent10_9,
    spcMsgPresent10_10,
    spcMsgPresent10_11,
    spcMsgPresent10_12,
    spcMsgPresent10_13,
    spcMsgPresent10_14,
    spcMsgPresent10_15,
    spcMsgPresent10_16,
    spcMsgPresent10_17,
    spcMsgPresent10_18,
    spcMsgPresent10_19,
    spcMsgPresent10_20,
};

ccEvMsgData spcMsgPresent11_1[5] = {
    { 0x100, 0, "Phew mmm... Sow at z this thin Gg?\0\0" },
    { 0x100, 0, "Tanks! Eye ru glad lia except this.\0\0" },
    { 0x100, 0, "Tanks! U sure are ah nai su per son.\0\0" },
    { 0x100, 0, "Itza eff U now just watt eye knead.\0\0" },
    { 0x100, 0, "Tank U... Eye field thor tzoff em\0bra sedd tank ink u like this.\0" },
};

ccEvMsgData* spcMsgPresent11[21] = {
    0,
    spcMsgPresent11_1,
    spcMsgPresent10_2,
    spcMsgPresent10_3,
    spcMsgPresent10_4,
    spcMsgPresent10_5,
    spcMsgPresent10_6,
    spcMsgPresent10_7,
    spcMsgPresent10_8,
    spcMsgPresent10_9,
    spcMsgPresent10_10,
    spcMsgPresent10_11,
    spcMsgPresent10_12,
    spcMsgPresent10_13,
    spcMsgPresent10_14,
    spcMsgPresent10_15,
    spcMsgPresent10_16,
    spcMsgPresent10_17,
    spcMsgPresent10_18,
    spcMsgPresent10_19,
    spcMsgPresent10_20,
};

ccEvMsgData inuMsg0[8] = {
    { 0x100, 0, "My name's Johnny, the stray Grunty.\0\0" },
    { 0x1, 0, "I'll die if I stop.\0\0" },
    { 0, 0, "Stop talking to me!\0\0" },
    { 0x1, 0, "I've never seen you around here\0before.\0" },
    { 0, 0, "Who... are you?\0\0" },
    { 0x1, 0, "Have you ever heard of Rocker\0Grunty?\0" },
    { 0x1, 0, "He was the fastest of our tribe.\0\0" },
    { 0, 0, "If you run into him, tell him I\0said \"hi.\"\0" },
};

ccEvMsgData inuMsg1[7] = {
    { 0x100, 0, "Th' name's Sal, the stray Grunty,\0don'tcha know.\0" },
    { 0x1, 0, "Are ya raisin' young'uns in\0th'stable out yonder?\0" },
    { 0, 0, "Them's be mine, don't ya know. Ya'd\0better raise 'em good!\0" },
    { 0x1, 0, "Th' air in this town be pure n'\0clean.\0" },
    { 0, 0, "Wouldn'tcha say?\0\0" },
    { 0x1, 0, "Ya heard'a Iron Grunty ain't ya?\0\0" },
    { 0, 0, "S'all right if'n ya don't. Gahead\0n' ferget it.\0" },
};

ccEvMsgData inuMsg2[7] = {
    { 0x100, 0, "Like, my name is Lottel, the stray\0Grunty?\0" },
    { 0x1, 0, "I like, enjoy wandering around here?\0\0" },
    { 0, 0, "So like, leave me alone okay?\0\0\0" },
    { 0x1, 0, "It's like, people here can't seem\0to relax?\0" },
    { 0, 0, "They should like, walk slower,\0don't you think?\0" },
    { 0x1, 0, "Like, have you ever heard of Bony\0Grunty?\0" },
    { 0, 0, "Really? Then like, whatever.\0\0" },
};

ccEvMsgData inuMsg3[7] = {
    { 0x100, 0, "My name is Suzie, the stray Grunty.\0\0" },
    { 0x1, 0, "I just love this town. Why, you ask?\0\0" },
    { 0, 0, "Heh heh heh.. That's none of your\0business.\0" },
    { 0x1, 0, "Do you mind? Just what are you\0staring at?\0" },
    { 0, 0, "You can stare all you like, but I\0won't trade with you.\0" },
    { 0x1, 0, "Do you know Aqua Grunty?\0\0" },
    { 0, 0, "No, you say? Well then, never mind.\0\0" },
};

ccEvMsgData chibiMsg[35] = {
    { 0x100, 0, "Daddy! I'm hungry, oink!\0\0" },
    { 0, 0, "I'm so hungry I'll eat anything!\0\0" },
    { 0, 0, "I'm hungry, oink! Gimme something\0to eat, oink!\0" },
    { 0x1, 0, "I wanna eat something minty, oink!\0\0" },
    { 0, 0, "They grow by a really hot square\0face, oink!\0" },
    { 0x1, 0, "I wanna eat something raw and\0spicy, oink!\0" },
    { 0, 0, "They grow by a really old weird\0weapon, oink!\0" },
    { 0x1, 0, "I wanna eat something juicy, oink!\0\0" },
    { 0, 0, "They grow by some ribs that used to\0be an ocean, oink!\0" },
    { 0x1, 0, "I wanna eat something really sweet\0and round, oink!\0" },
    { 0, 0, "They grow by a barnacle, oink!\0\0" },
    { 0x1, 0, "I wanna eat something cold and\0spicy, oink!\0" },
    { 0, 0, "They grow by a big Buddha\0statue, oink!\0" },
    { 0x1, 0, "I wanna eat something cold and\0really sweet, oink!\0" },
    { 0, 0, "They grow by a really cold\0pillar, oink!\0" },
    { 0x1, 0, "I wanna eat something white and\0spicy, oink!\0" },
    { 0, 0, "They grow by a wall at the end of a\0maze, oink!\0" },
    { 0x1, 0, "I wanna eat something really\0sweet, oink!\0" },
    { 0, 0, "They grow by a big cocoon, oink!\0\0" },
    { 0x1, 0, "I wanna eat something that makes me\0big, oink!\0\0" },
    { 0, 0, "They grow in a mushroom boulder's\0shadow, oink!\0" },
    { 0x1, 0, "I wanna eat something noisy, oink!\0\0" },
    { 0, 0, "They grow by a pointy tower, oink!\0\0" },
    { 0x1, 0, "I wanna eat something crispy and\0sweet, oink!\0" },
    { 0, 0, "They grow deep in the green\0forest, oink!\0" },
    { 0x1, 0, "I wanna eat something really\0bitter, oink!\0" },
    { 0, 0, "They grow deep in a really dark\0labyrinth, oink!\0" },
    { 0x1, 0, "I wanna eat something really\0sour, oink!\0" },
    { 0, 0, "They grow deep in a really fancy\0gallery, oink!\0" },
    { 0x1, 0, "I wanna eat something really\0salty, oink!\0" },
    { 0, 0, "They grow in a really deep\0cave, oink!\0" },
    { 0x1, 0, "I wanna eat something that tastes\0like blood, oink!\0" },
    { 0, 0, "They grow in the stomach of a\0really scary monster, oink!\0" },
    { 0x1, 0, "I wanna eat something really\0expensive, oink!\0" },
    { 0, 0, "Some of them grow inside of an\0important story, oink!\0" },
};

ccEvMsgData chibiMsgB[35] = {
    { 0x100, 0, "Father! I'm hungry, oink!\0\0" },
    { 0, 0, "I'm so hungry, I'd eat anything!\0\0" },
    { 0, 0, "I'm hungry, oink! Feed me something\0to eat, oink!\0" },
    { 0x1, 0, "I wanna eat some Grunt Mints, oink!\0\0" },
    { 0, 0, "They grow near a very hot square\0face, oink!\0" },
    { 0x1, 0, "I wanna eat Twilight Onions, oink!\0\0" },
    { 0, 0, "They grow near a very old, strange\0weapon, oink!\0" },
    { 0x1, 0, "I wanna eat Snakey Cactus, oink!\0\0" },
    { 0, 0, "They grow near some ribs that were\0once an ocean, oink!\0" },
    { 0x1, 0, "I wanna eat Oh No Melon, oink!\0\0" },
    { 0, 0, "They grow near barnacles, oink!\0\0" },
    { 0x1, 0, "I wanna eat Cordyceps, oink!\0\0" },
    { 0, 0, "They grow near a large statue of\0Buddha, oink!\0\0" },
    { 0x1, 0, "I wanna eat White Cherries, oink!\0\0" },
    { 0, 0, "They grow near a very cold\0pillar, oink!\0" },
    { 0x1, 0, "I wanna eat Root Vegetables, oink!\0\0" },
    { 0, 0, "They grow near a wall at the end of\0the labyrinth, oink!\0" },
    { 0x1, 0, "I wanna eat La Pumpkins, oink!\0\0" },
    { 0, 0, "They grow near huge cocoons, oink!\0\0" },
    { 0x1, 0, "I wanna eat Mushrooms, oink!\0\0" },
    { 0, 0, "They grow in the shadow of mushroom\0boulders, oink!\0" },
    { 0x1, 0, "I wanna eat Mandragoras, oink!\0\0" },
    { 0, 0, "They grow near pointed towers, oink!\0\0" },
    { 0x1, 0, "I wanna eat Piney Apples, oink!\0\0" },
    { 0, 0, "They grow deep in the green\0forests, oink!\0" },
    { 0x1, 0, "I wanna eat Immature Eggs, oink!\0\0" },
    { 0, 0, "They grow deep in a very dark\0labyrinth, oink!\0\0" },
    { 0x1, 0, "I wanna eat Bear Cat Eggs, oink!\0\0" },
    { 0, 0, "They grow deep in a very fancy\0gallery, oink!\0" },
    { 0x1, 0, "I wanna eat Invisible Eggs, oink!\0\0" },
    { 0, 0, "They grow inside a very deep\0cave, oink!\0" },
    { 0x1, 0, "I wanna eat Bloody Eggs, oink!\0\0" },
    { 0, 0, "They grow in the stomach of a very\0scary monster, oink!\0" },
    { 0x1, 0, "I wanna eat Golden Eggs, oink!\0\0" },
    { 0, 0, "Just a few grow inside of an\0important story, oink!\0" },
};

ccEvMsgData pgEvoMsg[2] = {
    { 0x100, 0, "Huh!? There is something going on!\0\0" },
    { 0x100, 0, "Something is changing within its\0body. It is now turning into an\0adult!" },
};

ccEvMsgData kusoKizokuMsg[16] = {
    { 0x100, 0, "Oh, mon ami? Do you need me?\0\0" },
    { 0x1, 0, "Oh, mon ami! Thank you! I've become\0a fine gentleman because of you.\0" },
    { 0x1, 0, "To thank you for all your loving\0care, I want you to have this,\0mon ami!" },
    { 0x1, 0, "Use this in the field to call me,\0mon ami!\0" },
    { 0, 0, "I will repay my debt to you,\0mon ami!\0" },
    { 0x1, 0, "Although I am now a gentleman...\0There is no need for two Noble\0Grunties in this town." },
    { 0, 0, "Adieu! Thank you, mon ami!\0\0" },
    { 0x1, 0, "Oh, mon ami! Would you like to\0trade for my treasure?\0" },
    { 0, 0, "If you adore me, of course you'll\0give me something great, oui?\0" },
    { 0, 0, "Mon ami! Mon ami! Hahaha!!!\0\0" },
    { 0x1, 0, "Forgive me...\0\0\0" },
    { 0, 0, "...I was thinking of Felzen...\0Anyway, who are you?\0" },
    { 0x1, 0, "Compared to Marie Antionette,\0you're nothing. You'll be serving\0her for all eternity." },
    { 0, 0, "And me as well! AHAHAHAHAHA!\0\0" },
    { 0x1, 0, "Oh, mon ami! Thank you! I've become\0a fine gentleman because of you!\0" },
    { 0, 0, "I will repay my debt to you,\0mon ami!\0" },
};

ccEvMsgData kusoIronMsg[13] = {
    { 0x100, 0, "Master? How may I serve you, clang!\0\0" },
    { 0x1, 0, "Oh master! Thank you so much!\0Thanks to you, I'm fully grown,\0clang!" },
    { 0x1, 0, "To repay all your loving care,\0please accept this, clang!\0" },
    { 0x1, 0, "Use that in the field to call me,\0clang!\0" },
    { 0, 0, "I must repay my debt to you, clang!\0\0" },
    { 0x1, 0, "Although I'm now fully grown, there\0is no need for two Iron Grunties in\0this town, clang!" },
    { 0, 0, "I thank you clang! Farewell, clang!\0\0" },
    { 0, 0, "Master... I've missed you clang!\0Shall we trade, clang?\0" },
    { 0, 0, "Someday... I want to run about the\0field with you again, clang!\0" },
    { 0, 0, "My master... My back is not a\0beetle, clang!\0" },
    { 0, 0, "Oh master... The armor I wear is\0from my previous master, clang!\0" },
    { 0x1, 0, "Oh master! Thank you so much!\0Thanks to you, I'm fully grown,\0clang!" },
    { 0, 0, "I must repay my debt to you, clang!\0\0" },
};

ccEvMsgData poisonGusoMsg[15] = {
    { 0x100, 0, "Master? What is it, ribbit?\0\0" },
    { 0x1, 0, "Oh, master! Thank you, ribbit!\0Thanks to you, I've become an\0adult, ribbit!" },
    { 0x1, 0, "To thank you for raising me, please\0take this, ribbit!\0" },
    { 0x1, 0, "I want you to use that in the field\0to call me, ribbit!\0" },
    { 0, 0, "I must repay my debt to you, ribbit!\0\0" },
    { 0, 0, "Although I've become an adult,\0there is no need for two Poison\0Grunties in this town, ribbit!" },
    { 0, 0, "Goodbye, ribbit! Thank you, ribbit!\0\0" },
    { 0, 0, "Master? You're extra red today,\0ribbit! Shall we trade, ribbit?\0" },
    { 0x1, 0, "I'm all alone, ribbit... No one\0will be my friend, ribbit.\0" },
    { 0, 0, "How am I different from everyone\0else, ribbit?\0\0" },
    { 0x1, 0, "In spite of myself, I can see many\0many things, ribbit!\0" },
    { 0, 0, "I'm always watching you, master,\0ribbit!\0" },
    { 0, 0, "I want you to speak to me more,\0ribbit... Master, do you dislike\0me, ribbit?" },
    { 0x1, 0, "Ohh, master! Thank you, ribbit!\0Thanks to you, I've become an\0adult, ribbit!" },
    { 0, 0, "I must repay my debt to you, ribbit!\0\0" },
};

ccEvMsgData kusoBoneMsg[17] = {
    { 0x100, 0, "Master? What is it, rattle!?\0\0" },
    { 0x1, 0, "Master! Thank you, rattle! Thanks\0to you, I've grown up, rattle!\0" },
    { 0x1, 0, "Thank you for raising me, I give\0you this, rattle!\0" },
    { 0x1, 0, "Use that in the field to call me,\0rattle!\0" },
    { 0, 0, "I must repay my debt to you, rattle!\0\0" },
    { 0x1, 0, "Although I'm grown up now, rattle.\0There's no need for two Bony\0Grunties in this town, rattle." },
    { 0, 0, "Goodbye, rattle. Thank you, rattle.\0\0" },
    { 0, 0, "I'll trade you a rich and smooth\0item for a thick yummy one, rattle!\0" },
    { 0, 0, "My bony body is filled with dreams,\0rattle!\0" },
    { 0, 0, "Even if only my bones remain, they\0will come true, rattle! rattle?\0" },
    { 0, 0, "No matter what, I'll always have my\0bones, rattle!\0" },
    { 0, 0, "Master! Thank you, rattle! Thanks\0to you, I've grown up, rattle!\0" },
    { 0, 0, "I must repay my debt to you, rattle!\0\0" },
    { 0, 0, "Shall we trade, rattle?\0\0" },
    { 0, 0, "Is that all right, rattle? OK,\0rattle!\0" },
    { 0, 0, "You want to trade again, rattle?\0\0" },
    { 0, 0, "Let's trade again sometime, rattle!\0\0" },
};

ccEvMsgData suneGusoMsg[18] = {
    { 0x100, 0, "Chief? What is it, hisss!\0\0" },
    { 0x1, 0, "Chief! Thank you, hisss! Thanks to\0you, I'm full grown, hisss!\0\0" },
    { 1, 0, "To thank you for raising me, I give\0you this, hisss!\0" },
    { 0, 0, "Use that in the field to call\0me, hisss!\0" },
    { 0, 0, "I do very good work for you, hisss!\0\0" },
    { 0x1, 0, "Although I'm fully grown, there\0isn't a need for two Snakey\0Grunties in this town, hisss!" },
    { 0, 0, "Goodbye, hisss! Thank you, hisss!\0\0" },
    { 0, 0, "Let's trade my nice goods for\0Chief's nice goods, hisss!\0" },
    { 0, 0, "I am... a little devil, hisss!\0\0" },
    { 0, 0, "Where to? We should go together,\0hisss!\0" },
    { 0x1, 0, "Hisss...\0\0" },
    { 0, 0, "Too noisy, hisss? This is the only\0way that I talk, hisss!\0" },
    { 0x1, 0, "Chief!! Thank you, hisss! Thanks to\0you, I'm full grown, hisss!\0" },
    { 0, 0, "I do very good work for you, hisss!\0\0" },
    { 0, 0, "Would you like to trade, hisss?\0\0" },
    { 0, 0, "Is that okay, hisss? OK hisss!\0\0" },
    { 0, 0, "Want to trade again, hisss?\0\0" },
    { 0, 0, "See you again, hisss!\0\0" },
};

ccEvMsgData kusoAquaMsg[19] = {
    { 0, 0, "Red King? You need something,\0glubglub?\0" },
    { 0x1, 0, "Red King, thank you, glubglub!\0Thanks to you, I've matured,\0glubglub!" },
    { 0x1, 0, "To thank you for raising me, I want\0you to have this, glubglub!\0" },
    { 0x1, 0, "Use that in the field to call me,\0glubglub!\0" },
    { 0, 0, "I must repay my debt to you,\0glubglub!\0" },
    { 0x1, 0, "Although I'm now mature, this town\0just doesn't need two Aqua\0Grunties, glubglub!" },
    { 0, 0, "Goodbye, glubglub! Thank you,\0glubglub!\0" },
    { 0, 0, "Let's trade Red King's item for\0this item floating in the sea,\0glubglub!" },
    { 0, 0, "My heart is so pure, like my body,\0glubglub...\0\0" },
    { 0, 0, "My life will not be like foam\0drifting by, I will live fiercely,\0glubglub!" },
    { 0x1, 0, "Waves... I push and then pull...\0pull and then push... glubglub...\0" },
    { 0x1, 0, "...is not what I do.\0\0" },
    { 0, 0, "I will go when I go, glubglub!\0\0" },
    { 0x1, 0, "Red King, thank you, glubglub!\0Thanks to you, I've matured,\0glubglub!" },
    { 0, 0, "I must repay my debt to you,\0glubglub!\0" },
    { 0, 0, "What do you want to trade? Glubglub?\0\0" },
    { 0, 0, "Is that OK, glubglub? OK, glubglub!\0\0" },
    { 0, 0, "Want to trade more, glubglub?\0\0\0" },
    { 0, 0, "Let's do this again, glubglub!\0\0" },
};

ccEvMsgData kusoMilkMsg[17] = {
    { 0x100, 0, "Oh my, what is it, darling%9%A?\0\0" },
    { 0x1, 0, "Oh darling! Thank you%9%A! Thanks\0to you, I'm all grown up now%9%A!\0" },
    { 0x1, 0, "Oh my, now I can respond to\0darling's luv%9%A! Take this%9%A!\0" },
    { 0x1, 0, "Oh my, use that in the field to\0call me%9%A!\0" },
    { 0, 0, "Oh my, I'll repay my debt and then\0some%9%A!\0" },
    { 0x1, 0, "Although I'm all grown up now...\0There's no room for two Milky\0Grunties! Thank you%9%A." },
    { 0, 0, "But this isn't goodbye%9%A.\0\0" },
    { 0, 0, "Oh my, would you like to trade,\0darling%9%A?\0" },
    { 0, 0, "Darling, I love you!! Hee hee hee\0hee...%9%A\0" },
    { 0, 0, "Darling, if you cheat on me, I'll\0hit you with the super-ultra\0mega-atomic smash! Got it%9%A?!" },
    { 0, 0, "Darling, take me out, won't\0you%9%A? Oh my, why I'd go anywhere\0if it's with you, darling%9%A." },
    { 0x1, 0, "Oh darling! Thank you%9%A! Thanks\0to you, I'm all grown up now%9%A!\0" },
    { 0, 0, "Oh my, I'll repay my debt and then\0some%9%A!\0" },
    { 0, 0, "Oh my, what shall we trade%9%A?\0\0" },
    { 0, 0, "Is this OK%9%A? OK%9%A!\0\0" },
    { 0, 0, "Oh my, want to trade again%9%A?\0\0" },
    { 0, 0, "Oh my, next time%9%A!\0\0" },
};

ccEvMsgData kusoRockerMsg[17] = {
    { 0, 0, "Baby! What do you need?\0\0" },
    { 0x1, 0, "Thank you, baby! Thanks to you,\0I've gotten all big, baby!\0" },
    { 0x1, 0, "Even though I'm just a kid from the\0slums... you were kind, baby!\0Please take this, baby!" },
    { 0x1, 0, "Use that in the field and call me\0anytime, baby!\0" },
    { 0, 0, "On Saturday night, once I get\0started, you can't stop me, baby!\0" },
    { 0x1, 0, "Although I've gotten all big...\0baby, there's no need for two\0Rocker Grunties, baby!" },
    { 0, 0, "Goodbye, baby! My sweet honey!\0\0" },
    { 0, 0, "How about we trade my burning soul\0for what you got that's hot, baby?\0" },
    { 0, 0, "Real hot, baby...\0\0" },
    { 0, 0, "I'm burnin' up, baby...\0\0" },
    { 0, 0, "I'm catchin' fire, baby...\0\0" },
    { 0x1, 0, "Thank you, baby! Thanks to you,\0I've gotten all big, baby!\0" },
    { 0, 0, "On Saturday night, once I get\0started, you can't stop me, baby!\0" },
    { 0, 0, "What'll you trade, baby?\0\0" },
    { 0, 0, "OK with that, baby? OK, baby!\0\0\0" },
    { 0, 0, "Wanna trade again, baby?\0\0" },
    { 0, 0, "Until next time, baby!!\0\0" },
};

ccEvMsgData kusoWoodMsg[22] = {
    { 0x100, 0, "Heh heh! Can I help ya?\0\0" },
    { 0x1, 0, "Heh heh! Thank ye much! I feel\0like a new man!\0\0" },
    { 0x1, 0, "In return for your loving care,\0will you accept this?\0" },
    { 0x1, 0, "Just use that in the field to\0call me.\0" },
    { 0, 0, "Don't worry... Let an old man repay\0his debt...\0" },
    { 0x1, 0, "It's a shame... But this town needs\0only one Woody Grunty... ya hear!?\0" },
    { 0, 0, "So long! You have my gratitude...\0\0" },
    { 0, 0, "Even a codger like me has a \"rare\0item\" or two... Well now, wanna\0trade for one?\0\0\0\0\0\0\0\0" },
    { 0x1, 0, "I know it...\0\0" },
    { 0, 0, "I know darn good and well, just how\0much you've adventured.\0" },
    { 0x1, 0, "You...\0\0" },
    { 0x1, 0, "You're the splitting image of\0my son!\0\0\0" },
    { 0x1, 0, "Heh heh heh...\0\0" },
    { 0, 0, "I lied. Forgive me.\0\0" },
    { 0x1, 0, "It's as if... this old man were\0created by you...\0" },
    { 0, 0, "So how can I possibly refuse your\0request?\0" },
    { 0x1, 0, "Heh heh! Thank ye much! I feel\0like a new man!\0\0" },
    { 0, 0, "Don't worry... Let an old man repay\0his debt...\0" },
    { 0, 0, "Now... which one will you trade?\0\0" },
    { 0, 0, "That's the one? Alrighty, then!\0\0" },
    { 0, 0, "Looking to trade again?\0\0" },
    { 0, 0, "Next time, then!!\0\0" },
};

ccEvMsgData kiteSelfTalk[2] = {
    { 0x100, "#0", "(No sense being here...)\0\0" },
    { 0x100, "#0", "(I have a bad feeling... Let's not\0do it for now.)\0" },
};

ccEvMsgData bearMsg_00[1] = {
    { 0x100, 0, "Hmm? Do you want something from\0this old guy?\0" },
};

ccEvMsgData bearMsg_01[1] = {
    { 0, 0, "Oh sorry. It's the ramblings of an\0old guy. Just ignore it. Well,\0later." },
};

ccEvMsgData bearMsg_02[1] = {
    { 0, 0, "\0\0" },
};

ccEvMsgData bearMsg_03[2] = {
    { 0x1, 0, "Now that we can't PK, this world\0has gotten much more peaceful...\0" },
    { 0, 0, "You could PK before... It was the\0worst when the Crimson Knights\0disbanded..." },
};

ccEvMsgData bearMsg_04[2] = {
    { 0x1, 0, "If you're stuck, I'll help you.\0No... I guess this old guy is the\0one that's stuck..." },
    { 0, 0, "Sorry, it's about the real world.\0My deadline is close... hmmm...\0" },
};

ccEvMsgData bearMsg_05[2] = {
    { 0x1, 0, "I wonder what Tsukasa is doing now?\0\0" },
    { 0, 0, "Oh... it's a player that I know.\0There were a lot of things that\0happened..." },
};

ccEvMsgData bearMsg_06[2] = {
    { 0x1, 0, "Since you're here, why don't you\0trade with me?\0" },
    { 0, 0, "I've been here a while, so I've got\0some good stuff.\0" },
};

ccEvMsgData bearMsg_07[2] = {
    { 0x1, 0, "In this world I am not a geeky\0business man... but a swordsman.\0" },
    { 0, 0, "Well, it might just be an escape\0from reality, but that is why I\0like this world." },
};

ccEvMsgData bearMsg_08[2] = {
    { 0x1, 0, "I think about what happened... We\0may have been swallowed in some\0huge wave..." },
    { 0, 0, "Oh, it's just the old guy talking\0to himself. Don't mind me.\0" },
};

ccEvMsgData* bearMsg[48] = {
    bearMsg_00, bearMsg_01, bearMsg_02, bearMsg_00, bearMsg_01, bearMsg_02, bearMsg_00, bearMsg_01, bearMsg_02, bearMsg_00, bearMsg_01, bearMsg_02,
    bearMsg_00, bearMsg_01, bearMsg_02, bearMsg_00, bearMsg_01, bearMsg_02, bearMsg_03, bearMsg_04, bearMsg_05, bearMsg_06, bearMsg_07, bearMsg_08,
    bearMsg_00, bearMsg_00, bearMsg_00, bearMsg_00, bearMsg_00, bearMsg_00, bearMsg_00, bearMsg_00, bearMsg_00, bearMsg_00, bearMsg_00, bearMsg_00,
    bearMsg_00, bearMsg_00, bearMsg_00, bearMsg_00, bearMsg_00, bearMsg_00, bearMsg_00, bearMsg_00, bearMsg_00, bearMsg_00, bearMsg_00, bearMsg_00,
};

ccEvMsgData mimiruMsg_00[1] = {
    { 0x100, 0, "Hi! It's Mimiru!\0\0" },
};

ccEvMsgData mimiruMsg_01[2] = {
    { 0x1, 0, "Oh, sorry. I got a mail, so I'll\0talk to you later!\0" },
    { 0, 0, "What? We're changing the meeting\0place again?!\0\0" },
};

ccEvMsgData mimiruMsg_02[1] = {
    { 0, 0, "\0\0" },
};

ccEvMsgData mimiruMsg_03[1] = {
    { 0, 0, "Your friend looks like me. Maybe I\0should have chosen vivid colors\0when I created this character..." },
};

ccEvMsgData mimiruMsg_04[2] = {
    { 0x1, 0, "Yeah. A-20 just keeps going with\0that insane plan of hers. Why\0doesn't she think about me?!" },
    { 0, 0, "Don't you agree?\0\0" },
};

ccEvMsgData mimiruMsg_05[2] = {
    { 0x1, 0, "I guess it's not all right since\0the town is totally messed up...\0Oh, but is this..." },
    { 0, 0, "...caused by? Oh, sorry. Don't\0mind me.\0" },
};

ccEvMsgData mimiruMsg_06[1] = {
    { 0, 0, "I heard rumors that a monster\0shaped like a barbell was around...\0It can't be... right?" },
};

ccEvMsgData mimiruMsg_07[1] = {
    { 0, 0, "I've been playing this game for a\0while. I know I don't look it. I\0was just waiting around..." },
};

ccEvMsgData mimiruMsg_08[1] = {
    { 0, 0, "If you keep playing games you may\0not be able to log out!\0" },
};

ccEvMsgData* mimiruMsg[48] = {
    mimiruMsg_00, mimiruMsg_01, mimiruMsg_02, mimiruMsg_00, mimiruMsg_01, mimiruMsg_02, mimiruMsg_00, mimiruMsg_01, mimiruMsg_02, mimiruMsg_00,
    mimiruMsg_01, mimiruMsg_02, mimiruMsg_00, mimiruMsg_01, mimiruMsg_02, mimiruMsg_00, mimiruMsg_01, mimiruMsg_02, mimiruMsg_03, mimiruMsg_04,
    mimiruMsg_05, mimiruMsg_06, mimiruMsg_07, mimiruMsg_08, mimiruMsg_00, mimiruMsg_00, mimiruMsg_00, mimiruMsg_00, mimiruMsg_00, mimiruMsg_00,
    mimiruMsg_00, mimiruMsg_00, mimiruMsg_00, mimiruMsg_00, mimiruMsg_00, mimiruMsg_00, mimiruMsg_00, mimiruMsg_00, mimiruMsg_00, mimiruMsg_00,
    mimiruMsg_00, mimiruMsg_00, mimiruMsg_00, mimiruMsg_00, mimiruMsg_00, mimiruMsg_00, mimiruMsg_00, mimiruMsg_00,
};

ccEvMsgData crimMsg_00[1] = {
    { 0x100, 0, "What's up! I'm Crim, the Red\0Thunder. Did you want something?\0" },
};

ccEvMsgData crimMsg_01[1] = {
    { 0, 0, "OK! Well, are we done? I'm kinda\0busy these days...\0" },
};

ccEvMsgData crimMsg_02[1] = {
    { 0, 0, "\0\0" },
};

ccEvMsgData crimMsg_03[1] = {
    { 0, 0, "I hate what you call fads. You got\0a hot soul?\0\0" },
};

ccEvMsgData crimMsg_04[2] = {
    { 0x1, 0, "People live with numerous anxiety\0problems... but did you know that\0the answer lies in the heart?" },
    { 0, 0, "Listen to yourself... listen to\0your heart and soul and find the\0answer there!" },
};

ccEvMsgData crimMsg_05[2] = {
    { 0x1, 0, "\"Nashan. If you desire to know the\0truth then you must know that you\0also need the courage to accept it.\"" },
    { 0, 0, "...It's like my own personal spell.\0I can see something great in\0your eyes!" },
};

ccEvMsgData crimMsg_06[1] = {
    { 0, 0, "Do you know Rocker Grunty? He's got\0a hot soul just like me!\0" },
};

ccEvMsgData crimMsg_07[2] = {
    { 0x1, 0, "I guess you guys are the ones that\0we handed off to...\0" },
    { 0, 0, "I guess it's all over... Now we can\0enjoy this game as is!\0" },
};

ccEvMsgData crimMsg_08[1] = {
    { 0, 0, "\"The World\" is a game! If it's a\0game, you gotta enjoy it!\0" },
};

ccEvMsgData* crimMsg[48] = {
    crimMsg_00, crimMsg_01, crimMsg_02, crimMsg_00, crimMsg_01, crimMsg_02, crimMsg_00, crimMsg_01, crimMsg_02, crimMsg_00, crimMsg_01, crimMsg_02,
    crimMsg_00, crimMsg_01, crimMsg_02, crimMsg_00, crimMsg_01, crimMsg_02, crimMsg_03, crimMsg_04, crimMsg_05, crimMsg_06, crimMsg_07, crimMsg_08,
    crimMsg_00, crimMsg_00, crimMsg_00, crimMsg_00, crimMsg_00, crimMsg_00, crimMsg_00, crimMsg_00, crimMsg_00, crimMsg_00, crimMsg_00, crimMsg_00,
    crimMsg_00, crimMsg_00, crimMsg_00, crimMsg_00, crimMsg_00, crimMsg_00, crimMsg_00, crimMsg_00, crimMsg_00, crimMsg_00, crimMsg_00, crimMsg_00,
};

ccEvMsgData a20Msg_00[1] = {
    { 0x100, 0, "Heh heh...\0\0" },
};

ccEvMsgData a20Msg_01[1] = {
    { 0, 0, "Well I have to meet someone so I'm\0going. Hopefully I won't die this\0time..." },
};

ccEvMsgData a20Msg_02[1] = {
    { 0, 0, "\0\0" },
};

ccEvMsgData a20Msg_03[2] = {
    { 0x1, 0, "I keep running away so my level\0doesn't increase...\0" },
    { 0, 0, "But I've been to all the places\0with lower levels, so it's boring.\0" },
};

ccEvMsgData a20Msg_04[1] = {
    { 0, 0, "I'm looking for people to go with\0me, but when they find out where I\0want to go, they won't come." },
};

ccEvMsgData a20Msg_05[1] = {
    { 0, 0, "A-3 is still looking for the Golden\0Grunty. Probably upset that I got\0one..." },
};

ccEvMsgData a20Msg_06[1] = {
    { 0, 0, "I think I got taller, but maybe\0it's my imagination.\0" },
};

ccEvMsgData a20Msg_07[1] = {
    { 0, 0, "Do you want to trade with me? Oh,\0but I won't trade the Golden Grunty!\0" },
};

ccEvMsgData a20Msg_08[1] = {
    { 0, 0, "The people in the class started to\0play with me, although my level\0hasn't changed >_<" },
};

ccEvMsgData* a20Msg[48] = {
    a20Msg_00, a20Msg_01, a20Msg_02, a20Msg_00, a20Msg_01, a20Msg_02, a20Msg_00, a20Msg_01, a20Msg_02, a20Msg_00, a20Msg_01, a20Msg_02,
    a20Msg_00, a20Msg_01, a20Msg_02, a20Msg_00, a20Msg_01, a20Msg_02, a20Msg_03, a20Msg_04, a20Msg_05, a20Msg_06, a20Msg_07, a20Msg_08,
    a20Msg_00, a20Msg_00, a20Msg_00, a20Msg_00, a20Msg_00, a20Msg_00, a20Msg_00, a20Msg_00, a20Msg_00, a20Msg_00, a20Msg_00, a20Msg_00,
    a20Msg_00, a20Msg_00, a20Msg_00, a20Msg_00, a20Msg_00, a20Msg_00, a20Msg_00, a20Msg_00, a20Msg_00, a20Msg_00, a20Msg_00, a20Msg_00,
};

ccEvMsgData kazMsg_00[1] = {
    { 0x100, 0, "Oh, you're sis's friend... um...\0uh... hello.\0" },
};

ccEvMsgData kazMsg_01[1] = {
    { 0, 0, "Oh, don't tell sis about what I\0said! She is impossible when she\0gets pissed off~! :)" },
};

ccEvMsgData kazMsg_02[1] = {
    { 0, 0, "\0\0" },
};

ccEvMsgData kazMsg_03[2] = {
    { 0x1, 0, "Sis took away my terminal, so I'm\0accessing from the internet cafe\0now..." },
    { 0, 0, "She gets furious and says, \"Look\0what happened last time!\" ...But\0it's OK for her to play..." },
};

ccEvMsgData kazMsg_04[2] = {
    { 0x1, 0, "All sis talks about these days is\0you. Like you guys went to blah\0blah blah and stuff..." },
    { 0, 0, "............\0............\0Look after sis for me... :)" },
};

ccEvMsgData kazMsg_05[2] = {
    { 0x1, 0, "But how can you stand sis?\0\0" },
    { 0, 0, "If she wasn't my sister, I wouldn't\0even bother dealing with her... :)\0" },
};

ccEvMsgData* kazMsg[48] = {
    kazMsg_00, kazMsg_01, kazMsg_02, kazMsg_00, kazMsg_01, kazMsg_02, kazMsg_00, kazMsg_01, kazMsg_02, kazMsg_00, kazMsg_01, kazMsg_02,
    kazMsg_00, kazMsg_01, kazMsg_02, kazMsg_00, kazMsg_01, kazMsg_02, kazMsg_00, kazMsg_01, kazMsg_02, kazMsg_03, kazMsg_04, kazMsg_05,
    kazMsg_00, kazMsg_00, kazMsg_00, kazMsg_00, kazMsg_00, kazMsg_00, kazMsg_00, kazMsg_00, kazMsg_00, kazMsg_00, kazMsg_00, kazMsg_00,
    kazMsg_00, kazMsg_00, kazMsg_00, kazMsg_00, kazMsg_00, kazMsg_00, kazMsg_00, kazMsg_00, kazMsg_00, kazMsg_00, kazMsg_00, kazMsg_00,
};

ccEvMsgData siegMsg_00[1] = {
    { 0x100, 0, "Oh it's you. Thanks a lot!\0\0" },
};

ccEvMsgData siegMsg_01[1] = {
    { 0, 0, "I'm sure Balmung is leveling up as\0we speak! Can I go now?\0" },
};

ccEvMsgData siegMsg_02[1] = {
    { 0, 0, "\0\0" },
};

ccEvMsgData siegMsg_03[2] = {
    { 0x1, 0, "Balmung got stronger while I was\0asleep...\0" },
    { 0, 0, "But I'm sure I'll catch up! It\0sucks if the sword is better than\0you! :-)" },
};

ccEvMsgData siegMsg_04[2] = {
    { 0x1, 0, "I guess I should apologize to Mai...\0She had a violin competition and\0she couldn't practice for it." },
    { 0, 0, "But I'm sure she's fine! After\0she's done with it, we're going to\0play the game together!" },
};

ccEvMsgData siegMsg_05[2] = {
    { 0x1, 0, "I told Edajima I'll introduce my\0girlfriend so I better see him the\0next time I login with Mai..." },
    { 0, 0, "Actually, he helped me on stuff\0before I asked her out...\0" },
};

ccEvMsgData* siegMsg[48] = {
    siegMsg_00, siegMsg_01, siegMsg_02, siegMsg_00, siegMsg_01, siegMsg_02, siegMsg_00, siegMsg_01, siegMsg_02, siegMsg_00, siegMsg_01, siegMsg_02,
    siegMsg_00, siegMsg_01, siegMsg_02, siegMsg_00, siegMsg_01, siegMsg_02, siegMsg_00, siegMsg_01, siegMsg_02, siegMsg_03, siegMsg_04, siegMsg_05,
    siegMsg_00, siegMsg_00, siegMsg_00, siegMsg_00, siegMsg_00, siegMsg_00, siegMsg_00, siegMsg_00, siegMsg_00, siegMsg_00, siegMsg_00, siegMsg_00,
    siegMsg_00, siegMsg_00, siegMsg_00, siegMsg_00, siegMsg_00, siegMsg_00, siegMsg_00, siegMsg_00, siegMsg_00, siegMsg_00, siegMsg_00, siegMsg_00,
};

ccEvMsgData registMsg_00[4] = {
    { 0x100, 0, "Do you want to enter the Item\0Completion Challenge?\0" },
    { 0x1, 0, "You can register for the Item\0Completion here.\0\0" },
    { 0x1, 0, "When you open your Item List, all\0items you have or stored will be\0automatically logged in." },
    { 0, 0, "You can register at any of the\0towns.\0" },
};

ccEvMsgData* registMsg[5] = {
    registMsg_00, registMsg_00, registMsg_00, registMsg_00, registMsg_00,
};

ccEvMsgData registCompleteMsg[3] = {
    { 0x1, 0, "Congratulations! You have completed\0the Item Completion Challenge!!\0" },
    { 0x1, 0, "It was a difficult path. Thank you\0for your effort. You have spent too\0much time playing this game." },
    { 0, 0, "CC Corp. would like to give you\0these special items as a show of\0thanks." },
};
