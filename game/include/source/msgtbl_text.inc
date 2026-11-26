// Field, item and character messages (mode, speaker, three lines)

ccEvMsgData weaponMsg_01[3] = {
    { 0x100, 0, "Welcome.\0This is the Weapon Shop.\0\0" },
    { 0x1, 0, "You can use special skills by\0equipping weapons and armor.\0\0" },
    { 0, 0, "When you buy equipment pay\0attention to the skills, as well\0as the parameters.\0" },
};

ccEvMsgData* weaponMsg[sMerchantServerCount] = {
    weaponMsg_01,
    weaponMsg_01,
    weaponMsg_01,
    weaponMsg_01,
    weaponMsg_01,
};

ccEvMsgData fairyMsg_01[4] = {
    { 0x100, 0, "Welcome.\0You can store unused items here.\0\0" },
    { 0x1, 0, "Up to 99 different types of items\0can be stored.\0\0" },
    { 0x1, 0, "Up to 99 of each item can be\0stored. \0\0" },
    { 0, 0, "You can withdraw the stored items\0at any Elf's Haven.\0\0" },
};

ccEvMsgData* fairyMsg[sMerchantServerCount] = {
    fairyMsg_01,
    fairyMsg_01,
    fairyMsg_01,
    fairyMsg_01,
    fairyMsg_01,
};

ccEvMsgData itemMsg_01[3] = {
    { 0x100, 0, "Be prepared!!\0We've got many types of medicine\0for your health needs!\0" },
    { 0x1, 0, "It's common sense to take along\0plenty of healing medicine.\0\0" },
    { 0, 0, "If you have SP recovery medicine,\0you'll never have to worry about\0overusing your skills!\0" },
};

ccEvMsgData* itemMsg[sMerchantServerCount] = {
    itemMsg_01,
    itemMsg_01,
    itemMsg_01,
    itemMsg_01,
    itemMsg_01,
};

ccEvMsgData magicMsg_01[3] = {
    { 0x100, 0, "Welcome!\0Can I interest you in some\0magic scrolls?\0" },
    { 0x1, 0, "Scrolls are one-time use only,\0but it won't waste SP!\0\0" },
    { 0, 0, "It's also good to buy element\0skills you don't have.\0\0" },
};

ccEvMsgData* magicMsg[sMerchantServerCount] = {
    magicMsg_01,
    magicMsg_01,
    magicMsg_01,
    magicMsg_01,
    magicMsg_01,
};

ccEvMsgData recordMsg_01[2] = {
    { 0x100, 0, "Welcome!\0How about saving your adventure?\0\0" },
    { 0, 0, "I can save your data.\0Don't forget to stop by often\0during your adventure.\0" },
};

ccEvMsgData* recordMsg[sMerchantServerCount] = {
    recordMsg_01,
    recordMsg_01,
    recordMsg_01,
    recordMsg_01,
    recordMsg_01,
};

ccEvMsgData breedMsg_01[5] = {
    { 0x100, 0, "Welcome to Dun Loireag\0Grunty Ranch.\0\0" },
    { 0x1, 0, "Here you can feed the young of\0the legendary Grunty.\0\0" },
    { 0, 0, "It's always hungry.\0Please get its food from the\0areas.\0" },
    { 0x1, 0, "The Grunty Flute only calls the\0Grunty raised in the same town\0as the server you are in.\0" },
    { 0, 0, "Basically, you can only call\0a Grunty raised in \x83\xA6 server\0while you are in \x83\xA6 server.\0" },
};

ccEvMsgData breedMsg_02[5] = {
    { 0x100, 0, "Welcome to Carmina Gadelica\0Grunty Ranch.\0\0" },
    { 0x1, 0, "Here you can feed the young of\0the legendary Grunty.\0\0" },
    { 0, 0, "It's always hungry.\0Please get its food from the\0areas.\0" },
    { 0x1, 0, "The Grunty Flute only calls the\0Grunty raised in the same town\0as the server you are in.\0" },
    { 0, 0, "Basically, you can only call\0a Grunty raised in \x83\xA9 server\0while you are in \x83\xA9 server.\0" },
};

ccEvMsgData breedMsg_03[5] = {
    { 0x100, 0, "Welcome to Fort Ouph\0Grunty Ranch.\0\0" },
    { 0x1, 0, "Here you can feed the young of\0the legendary Grunty.\0\0" },
    { 0, 0, "It's always hungry.\0Please get its food from the\0areas.\0" },
    { 0x1, 0, "The Grunty Flute only calls the\0Grunty raised in the same town\0as the server you are in.\0" },
    { 0, 0, "Basically, you can only call\0a Grunty raised in \x83\xB0 server\0while you are in \x83\xB0 server.\0" },
};

ccEvMsgData breedMsg_04[5] = {
    { 0x100, 0, "Welcome to the Lia Fail\0Grunty Ranch.\0\0" },
    { 0x1, 0, "Here you can feed the young of\0the legendary Grunty.\0\0" },
    { 0, 0, "It's always hungry.\0Please get its food from the\0areas.\0" },
    { 0x1, 0, "The Grunty Flute only calls the\0Grunty raised in the same town\0as the server you are in.\0" },
    { 0, 0, "Basically, you can only call\0a Grunty raised in \x83\xB6 server\0while you are in \x83\xB6 server.\0" },
};

ccEvMsgData* breedMsg[sMerchantServerCount] = {
    breedMsg_01,
    breedMsg_01,
    breedMsg_02,
    breedMsg_03,
    breedMsg_04,
};

ccEvMsgData breedTeachMsg0[6] = {
    { 0x1, 0, "They have been revered as divine\0beings and are known as \"Sitters\"\0in this world.\0" },
    { 0x1, 0, "Their numbers have dwindled and\0are considered to be endangered.\0\0" },
    { 0x1, 0, "It's even more rare to see a\0child these days. You're lucky\0to be able to raise one.\0" },
    { 0x1, 0, "Grunties wandering in the town\0are wild, and do not eat.\0\0" },
    { 0x1, 0, "This is because they are adults.\0\0\0" },
    { 0, 0, "Give the food you've gathered to\0this child.\0\0" },
};

ccEvMsgData breedTeachMsg1[5] = {
    { 0x1, 0, "I'm sure you've noticed already,\0but foods grow in each area.\0\0" },
    { 0x1, 0, "Gather them in the fields and\0dungeons and feed them to the\0Grunty.\0" },
    { 0x1, 0, "If you talk to it, it'll tell you\0what it wants, so please give\0it what it asks.\0" },
    { 0x1, 0, "It will eat whatever you give it,\0but there's no way to tell how it\0will mature.\0" },
    { 0, 0, "But then again, it may be good\0to feed them different things.\0\0" },
};

ccEvMsgData breedTeachMsg2[5] = {
    { 0x1, 0, "A Grunty will become an adult by\0feeding it.\0\0" },
    { 0x1, 0, "As it matures, its body size\0increases and it will talk\0differently.\0" },
    { 0x1, 0, "At first, its requests will be\0vague, but as it matures, it\0will be more specific.\0" },
    { 0x1, 0, "At first, just feed it.\0\0\0" },
    { 0, 0, "Once the requests become more\0specific, you should probably\0feed it what it wants.\0" },
};

ccEvMsgData breedTeachMsg3[4] = {
    { 0x1, 0, "They have been revered as divine\0beings and known as \"Sitters\"\0in this world.\0" },
    { 0x1, 0, "Their members have dwindled and\0are considered to be endangered.\0\0" },
    { 0x1, 0, "It's even more rare to see a\0child these days.. You're lucky\0to be able to raise one.\0" },
    { 0, 0, "Grunties wandering in the town\0are wild, and do not eat.\0\0" },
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

ccEvMsgData sysopeMsg[3] = {
    { 0x1, 0, "Thank you for playing \"The World.\"\0\0\0" },
    { 0x1, 0, "This area is currently unstable\0due to corrupted data\0configurations.\0" },
    { 0, 0, "Please return to the field\0immediately and Gate Out to\0the town.\0" },
};

ccEvMsgData pcMsg0_00[1] = {
    { 0x100, 0, "Oh, ah...\0Hello...\0\0" },
};

ccEvMsgData pcMsg0_10[1] = {
    { 0, 0, "Um... I really don't like to talk\0much... There's nothing to talk\0about.\0" },
};

ccEvMsgData pcMsg0_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg0_01[1] = {
    { 0, 0, "Hel... hello... \0I'm not used to this...\0\0" },
};

ccEvMsgData pcMsg0_11[1] = {
    { 0, 0, "This is all new to me.\0\0\0" },
};

ccEvMsgData pcMsg0_21[1] = {
    { 0, 0, "People pick on me 'cuz I can be\0a little clumsy.\0\0" },
};

ccEvMsgData pcMsg0_02[2] = {
    { 0x1, 0, "I didn't know how to use the\0Chaos Gate when I started.\0\0" },
    { 0, 0, "But this guy named Orca showed\0me how... want to thank him\0sometime...\0" },
};

ccEvMsgData pcMsg0_12[2] = {
    { 0x1, 0, "I didn't know how to equip, so I\0asked Cima how, and I was told to\0pack up and leave \"The World.\"\0" },
    { 0, 0, "Online games have both cool\0people and rude people...\0\0" },
};

ccEvMsgData pcMsg0_22[2] = {
    { 0x1, 0, "Didn't you ever have to stay after\0school when you didn't finish your\0lunch?\0" },
    { 0, 0, "I hated carrots, so I snuck 'em\0into my backpack when the teacher\0wasn't looking. Heh heh.\0" },
};

ccEvMsgData pcMsg0_03[1] = {
    { 0, 0, "I was surprised when the server\0went down. I didn't know that\0could happen.\0" },
};

ccEvMsgData pcMsg0_13[1] = {
    { 0, 0, "Cima...?! What? I'd never give her\0the time of day! Haha.\0\0" },
};

ccEvMsgData pcMsg0_23[1] = {
    { 0, 0, "The server suddenly crashed, and I\0just lost it! But it was cool 'cuz\0no one can see you freak out.\0" },
};

ccEvMsgData pcMsg0_04[1] = {
    { 0, 0, "Seems like things are returning\0normal. I can get back to\0\x83\xA9 server now.\0" },
};

ccEvMsgData pcMsg0_14[1] = {
    { 0, 0, "Seems like things are returning\0normal. I can get back to\0\x83\xA9 server now.\0" },
};

ccEvMsgData pcMsg0_24[1] = {
    { 0, 0, "Seems like things are returning\0normal. I can get back to\0\x83\xA9 server now.\0" },
};

ccEvMsgData pcMsg0_05[1] = {
    { 0, 0, "There have been a lot of server\0problems lately...\0Is it always like this?\0" },
};

ccEvMsgData pcMsg0_15[1] = {
    { 0, 0, "There have been a lot of server\0problems lately...\0Is it always like this?\0" },
};

ccEvMsgData pcMsg0_25[1] = {
    { 0, 0, "There have been a lot of server\0problems lately...\0Is it always like this?\0" },
};

ccEvMsgData pcMsg0_06[1] = {
    { 0, 0, "They say it's hackers... I wonder\0if it's really OK...?\0\0" },
};

ccEvMsgData pcMsg0_16[1] = {
    { 0, 0, "They say it's hackers... I wonder\0if it's really OK...?\0\0" },
};

ccEvMsgData pcMsg0_26[1] = {
    { 0, 0, "They say it's hackers... I wonder\0if it's really OK...?\0\0" },
};

ccEvMsgData pcMsg0_07[1] = {
    { 0, 0, "Lately, I just feel great playing\0this game.\0\0" },
};

ccEvMsgData pcMsg0_17[1] = {
    { 0, 0, "Lately, I just feel great playing\0this game.\0\0" },
};

ccEvMsgData pcMsg0_27[1] = {
    { 0, 0, "Lately, I just feel great playing\0this game.\0\0" },
};

ccEvMsgData* pcMsg0[48] = {
    pcMsg0_00,
    pcMsg0_10,
    pcMsg0_20,
    pcMsg0_01,
    pcMsg0_11,
    pcMsg0_21,
    pcMsg0_02,
    pcMsg0_12,
    pcMsg0_22,
    pcMsg0_03,
    pcMsg0_13,
    pcMsg0_23,
    pcMsg0_04,
    pcMsg0_14,
    pcMsg0_24,
    pcMsg0_05,
    pcMsg0_15,
    pcMsg0_25,
    pcMsg0_06,
    pcMsg0_16,
    pcMsg0_26,
    pcMsg0_07,
    pcMsg0_17,
    pcMsg0_27,
    pcMsg0_01,
    pcMsg0_01,
    pcMsg0_01,
    pcMsg0_01,
    pcMsg0_01,
    pcMsg0_01,
    pcMsg0_01,
    pcMsg0_01,
    pcMsg0_01,
    pcMsg0_01,
    pcMsg0_01,
    pcMsg0_01,
    pcMsg0_01,
    pcMsg0_01,
    pcMsg0_01,
    pcMsg0_01,
    pcMsg0_01,
    pcMsg0_01,
    pcMsg0_01,
    pcMsg0_01,
    pcMsg0_01,
    pcMsg0_01,
    pcMsg0_01,
    pcMsg0_01,
};

ccEvMsgData pcMsg1_00[1] = {
    { 0x100, 0, "Hi!\0What level are you?\0\0" },
};

ccEvMsgData pcMsg1_10[1] = {
    { 0, 0, "What? You wanna hear about my\0workout sessions? Later, OK?\0\0" },
};

ccEvMsgData pcMsg1_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg1_01[1] = {
    { 0, 0, "It's hard to level up...\0Or is it just me?\0\0" },
};

ccEvMsgData pcMsg1_11[2] = {
    { 0x1, 0, "I'm trying to work out more and\0stay healthy.\0\0" },
    { 0, 0, "I'm drinking protein right now,\0but it's so gross. Know of any \0way to make it go down easier?\0" },
};

ccEvMsgData pcMsg1_21[1] = {
    { 0, 0, "Anyway, listen. I always chicken\0out at the most crucial moments.\0What's wrong with me?\0" },
};

ccEvMsgData pcMsg1_02[1] = {
    { 0, 0, "This guy called Orca got me\0out of a bad situation once...\0\0" },
};

ccEvMsgData pcMsg1_12[2] = {
    { 0x1, 0, "I'm trying to work out more and\0stay healthy.\0\0" },
    { 0, 0, "I once went on this vigorous\0workout regimen and was\0hospitalized.\0" },
};

ccEvMsgData pcMsg1_22[1] = {
    { 0, 0, "I tried to boost my confidence by\0being in a play, but I was so\0nervous I totally forgot my lines.\0" },
};

ccEvMsgData pcMsg1_03[1] = {
    { 0, 0, "The server went down and\0all my hours of leveling\0up went down as well...\0" },
};

ccEvMsgData pcMsg1_13[2] = {
    { 0x1, 0, "I'm trying to work out more and\0stay healthy.\0\0" },
    { 0, 0, "I'm starting to become all muscle.\0but I heard that muscle made from\0protein is all fake muscle.\0" },
};

ccEvMsgData pcMsg1_23[1] = {
    { 0, 0, "If I can't level up in the game,\0Then I'll level up in real life\0by working out...\0" },
};

ccEvMsgData pcMsg1_04[1] = {
    { 0, 0, "\x83\xA9 opened again, so I'm going\0to level up like crazy.\0\0" },
};

ccEvMsgData pcMsg1_14[1] = {
    { 0, 0, "\x83\xA9 opened again, so I'm going\0to level up like crazy.\0\0" },
};

ccEvMsgData pcMsg1_24[1] = {
    { 0, 0, "\x83\xA9 opened again, so I'm going\0to level up like crazy.\0\0" },
};

ccEvMsgData pcMsg1_05[1] = {
    { 0, 0, "With all these problems, I don't \0have the luxury to level up...\0\0" },
};

ccEvMsgData pcMsg1_15[1] = {
    { 0, 0, "With all these problems, I don't \0have the luxury to level up...\0\0" },
};

ccEvMsgData pcMsg1_25[1] = {
    { 0, 0, "With all these problems, I don't \0have the luxury to level up...\0\0" },
};

ccEvMsgData pcMsg1_06[1] = {
    { 0, 0, "Hackers must be responsible for\0why I can't increase my levels!!!\0\0" },
};

ccEvMsgData pcMsg1_16[1] = {
    { 0, 0, "Hackers must be responsible for\0why I can't increase my levels!!!\0\0" },
};

ccEvMsgData pcMsg1_26[1] = {
    { 0, 0, "Hackers must be responsible for\0why I can't increase my levels!!!\0\0" },
};

ccEvMsgData pcMsg1_07[1] = {
    { 0, 0, "Since I started forming parties\0with friends, who cares about \0leveling up. =)\0" },
};

ccEvMsgData pcMsg1_17[1] = {
    { 0, 0, "Since I started forming parties\0with friends, who cares about \0leveling up. =)\0" },
};

ccEvMsgData pcMsg1_27[1] = {
    { 0, 0, "Since I started forming parties\0with friends, who cares about \0leveling up. =)\0" },
};

ccEvMsgData* pcMsg1[48] = {
    pcMsg1_00,
    pcMsg1_10,
    pcMsg1_20,
    pcMsg1_01,
    pcMsg1_11,
    pcMsg1_21,
    pcMsg1_02,
    pcMsg1_12,
    pcMsg1_22,
    pcMsg1_03,
    pcMsg1_13,
    pcMsg1_23,
    pcMsg1_04,
    pcMsg1_14,
    pcMsg1_24,
    pcMsg1_05,
    pcMsg1_15,
    pcMsg1_25,
    pcMsg1_06,
    pcMsg1_16,
    pcMsg1_26,
    pcMsg1_07,
    pcMsg1_17,
    pcMsg1_27,
    pcMsg1_01,
    pcMsg1_01,
    pcMsg1_01,
    pcMsg1_01,
    pcMsg1_01,
    pcMsg1_01,
    pcMsg1_01,
    pcMsg1_01,
    pcMsg1_01,
    pcMsg1_01,
    pcMsg1_01,
    pcMsg1_01,
    pcMsg1_01,
    pcMsg1_01,
    pcMsg1_01,
    pcMsg1_01,
    pcMsg1_01,
    pcMsg1_01,
    pcMsg1_01,
    pcMsg1_01,
    pcMsg1_01,
    pcMsg1_01,
    pcMsg1_01,
    pcMsg1_01,
};

ccEvMsgData pcMsg2_00[1] = {
    { 0x100, 0, "Hey, hangin' in there?\0\0\0" },
};

ccEvMsgData pcMsg2_10[2] = {
    { 0x1, 0, "Hey can you check out my English\0accent?\0\0" },
    { 0, 0, "Dis is a pain. How's that sound?\0OK?\0\0" },
};

ccEvMsgData pcMsg2_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg2_01[1] = {
    { 0, 0, "You're a newbie right?\0I can tell by the way you move.\0\0" },
};

ccEvMsgData pcMsg2_11[2] = {
    { 0x1, 0, "Hey, do you watch a lot of anime?\0I only watch it once in a while.\0\0" },
    { 0, 0, "Did you watch \"Supernova\" this\0week? It's awesome! Is Kaneto\0Shiozame the captain's voice?\0" },
};

ccEvMsgData pcMsg2_21[1] = {
    { 0, 0, "I'm gonna learn more English\0since I'm gonna be talking to\0foreigners online.\0" },
};

ccEvMsgData pcMsg2_02[1] = {
    { 0, 0, "You're a newbie right?\0I can tell by the way you move.\0\0" },
};

ccEvMsgData pcMsg2_12[2] = {
    { 0x1, 0, "Hey, do you watch a lot of anime?\0I only watch it once in a while.\0\0" },
    { 0, 0, "Did you watch \"Magical Miss Nova\"?\0I just love how she says, \"Bippity\0bop\" when she casts spells.\0" },
};

ccEvMsgData pcMsg2_22[2] = {
    { 0x1, 0, "My English is getting better.\0Listen!\0\0" },
    { 0, 0, "Am I a flower?\0Yes. I am.\0See? Perfect.\0" },
};

ccEvMsgData pcMsg2_03[1] = {
    { 0, 0, "Remember the latest server crash?\0Just don't hit the reset button\0and stay calm.\0" },
};

ccEvMsgData pcMsg2_13[2] = {
    { 0x1, 0, "Hey, do you watch a lot of anime?\0I only watch it once in a while.\0\0" },
    { 0, 0, "I was watching \"Novamon\" when\0the server crashed, so I was OK.\0\0" },
};

ccEvMsgData pcMsg2_23[1] = {
    { 0, 0, "I think it's better if I study\0abroad.\0\0" },
};

ccEvMsgData pcMsg2_04[1] = {
    { 0, 0, "Hey, you look kinda pale...\0...just kidding, it's the game.\0=)\0" },
};

ccEvMsgData pcMsg2_14[1] = {
    { 0, 0, "Hey, you look kinda pale...\0...just kidding, it's the game.\0=)\0" },
};

ccEvMsgData pcMsg2_24[1] = {
    { 0, 0, "Hey, you look kinda pale...\0...just kidding, it's the game.\0=)\0" },
};

ccEvMsgData pcMsg2_05[1] = {
    { 0, 0, "It's been getting crazy lately.\0Maybe it's time for you to quit\0too.\0" },
};

ccEvMsgData pcMsg2_15[1] = {
    { 0, 0, "It's been getting crazy lately.\0Maybe it's time for you to quit\0too.\0" },
};

ccEvMsgData pcMsg2_25[1] = {
    { 0, 0, "It's been getting crazy lately.\0Maybe it's time for you to quit\0too.\0" },
};

ccEvMsgData pcMsg2_06[1] = {
    { 0, 0, "Did you hear? Apparently hackers\0caused the recent problems.\0\0" },
};

ccEvMsgData pcMsg2_16[1] = {
    { 0, 0, "Did you hear? Apparently hackers\0caused the recent problems.\0\0" },
};

ccEvMsgData pcMsg2_26[1] = {
    { 0, 0, "Did you hear? Apparently hackers\0caused the recent problems.\0\0" },
};

ccEvMsgData pcMsg2_07[2] = {
    { 0x1, 0, "Hmm? You sure look fresh.\0Did something good happen?\0\0" },
    { 0, 0, "Yeah right...\0It's the game... =)\0\0" },
};

ccEvMsgData pcMsg2_17[2] = {
    { 0x1, 0, "Hmm? You sure look fresh.\0Did something good happen?\0\0" },
    { 0, 0, "Yeah right...\0It's the game... =)\0\0" },
};

ccEvMsgData pcMsg2_27[2] = {
    { 0x1, 0, "Hmm? You sure look fresh.\0Did something good happen?\0\0" },
    { 0, 0, "Yeah right...\0It's the game... =)\0\0" },
};

ccEvMsgData* pcMsg2[48] = {
    pcMsg2_00,
    pcMsg2_10,
    pcMsg2_20,
    pcMsg2_01,
    pcMsg2_11,
    pcMsg2_21,
    pcMsg2_02,
    pcMsg2_12,
    pcMsg2_22,
    pcMsg2_03,
    pcMsg2_13,
    pcMsg2_23,
    pcMsg2_04,
    pcMsg2_14,
    pcMsg2_24,
    pcMsg2_05,
    pcMsg2_15,
    pcMsg2_25,
    pcMsg2_06,
    pcMsg2_16,
    pcMsg2_26,
    pcMsg2_07,
    pcMsg2_17,
    pcMsg2_27,
    pcMsg2_01,
    pcMsg2_01,
    pcMsg2_01,
    pcMsg2_01,
    pcMsg2_01,
    pcMsg2_01,
    pcMsg2_01,
    pcMsg2_01,
    pcMsg2_01,
    pcMsg2_01,
    pcMsg2_01,
    pcMsg2_01,
    pcMsg2_01,
    pcMsg2_01,
    pcMsg2_01,
    pcMsg2_01,
    pcMsg2_01,
    pcMsg2_01,
    pcMsg2_01,
    pcMsg2_01,
    pcMsg2_01,
    pcMsg2_01,
    pcMsg2_01,
    pcMsg2_01,
};

ccEvMsgData pcMsg3_00[1] = {
    { 0x100, 0, "Wish I could get good items...\0\0\0" },
};

ccEvMsgData pcMsg3_10[1] = {
    { 0, 0, "When you hear about unfortunate\0incidents, doesn't it make you\0feel you're lucky to be here?\0" },
};

ccEvMsgData pcMsg3_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg3_01[1] = {
    { 0, 0, "I never have any luck....\0Seems to be the same with\0areas...\0" },
};

ccEvMsgData pcMsg3_11[1] = {
    { 0, 0, "Something eerie happened to me today.\0" "50 black cats appeared before me and\0just stared at me. What do you think?\0" },
};

ccEvMsgData pcMsg3_21[2] = {
    { 0x1, 0, "...? Hey! There's something on your\0shoulder!\0\0" },
    { 0, 0, "What? No, I haven't seen any kind\0of powerful warrior ghosts!\0\0" },
};

ccEvMsgData pcMsg3_02[2] = {
    { 0x1, 0, "The only rare item that I have...\0\0\0" },
    { 0, 0, "I got it from Orca...\0Wonder what he's doing these\0days...\0" },
};

ccEvMsgData pcMsg3_12[2] = {
    { 0x1, 0, "I think I'm one of those girls that\0are forever cursed or something...\0you know?\0" },
    { 0, 0, "Yeah, that's it.\0I wonder what's gonna happen next?\0\0" },
};

ccEvMsgData pcMsg3_22[2] = {
    { 0x1, 0, "You know what? Just between you\0and me... I see... ghosts...\0\0" },
    { 0, 0, "There's a girl with a white face\0behind you...!!!\0\0" },
};

ccEvMsgData pcMsg3_03[1] = {
    { 0, 0, "I lost the rare item when the\0server crashed...\0How unlucky can I get...\0" },
};

ccEvMsgData pcMsg3_13[1] = {
    { 0, 0, "I hope the server didn't crash\0because of my bad luck...?!\0Hey, why are you looking away!?\0" },
};

ccEvMsgData pcMsg3_23[2] = {
    { 0, 0, "Just between you and me...\0I see... ghosts...\0\0" },
    { 0x1, 0, "Like, I see a stone figure behind\0you. Hmmm... what does it all\0mean?\0" },
};

ccEvMsgData pcMsg3_04[1] = {
    { 0, 0, "Maybe I'll find some new stuff\0in \x83\xA9 server...\0Huh, yeah right...\0" },
};

ccEvMsgData pcMsg3_14[1] = {
    { 0, 0, "Maybe I'll find some new stuff\0in \x83\xA9 server...\0Huh, yeah right...\0" },
};

ccEvMsgData pcMsg3_24[1] = {
    { 0, 0, "Maybe I'll find some new stuff\0in \x83\xA9 server...\0Huh, yeah right...\0" },
};

ccEvMsgData pcMsg3_05[1] = {
    { 0, 0, "They call me \"Lady Luckless\".\0But I've only been lucky at...\0getting food poisoning...\0" },
};

ccEvMsgData pcMsg3_15[1] = {
    { 0, 0, "They call me \"Lady Luckless\".\0But I've only been lucky at...\0getting food poisoning...\0" },
};

ccEvMsgData pcMsg3_25[1] = {
    { 0, 0, "They call me \"Lady Luckless\".\0But I've only been lucky at...\0getting food poisoning...\0" },
};

ccEvMsgData pcMsg3_06[1] = {
    { 0, 0, "Viruses are scary...\0\0\0" },
};

ccEvMsgData pcMsg3_16[1] = {
    { 0, 0, "Viruses are scary...\0\0\0" },
};

ccEvMsgData pcMsg3_26[1] = {
    { 0, 0, "Viruses are scary...\0\0\0" },
};

ccEvMsgData pcMsg3_07[2] = {
    { 0x1, 0, "Look at this!!\0Even with my horrible luck I\0got a rare item!\0" },
    { 0, 0, "They can't call me\0\"Lady Luckless\" anymore!!\0\0" },
};

ccEvMsgData pcMsg3_17[2] = {
    { 0x1, 0, "Look at this!!\0Even with my horrible luck I\0got a rare item!\0" },
    { 0, 0, "They can't call me\0\"Lady Luckless\" anymore!!\0\0" },
};

ccEvMsgData pcMsg3_27[2] = {
    { 0x1, 0, "Look at this!!\0Even with my horrible luck I\0got a rare item!\0" },
    { 0, 0, "They can't call me\0\"Lady Luckless\" anymore!!\0\0" },
};

ccEvMsgData* pcMsg3[48] = {
    pcMsg3_00,
    pcMsg3_10,
    pcMsg3_20,
    pcMsg3_01,
    pcMsg3_11,
    pcMsg3_21,
    pcMsg3_02,
    pcMsg3_12,
    pcMsg3_22,
    pcMsg3_03,
    pcMsg3_13,
    pcMsg3_23,
    pcMsg3_04,
    pcMsg3_14,
    pcMsg3_24,
    pcMsg3_05,
    pcMsg3_15,
    pcMsg3_25,
    pcMsg3_06,
    pcMsg3_16,
    pcMsg3_26,
    pcMsg3_07,
    pcMsg3_17,
    pcMsg3_27,
    pcMsg3_01,
    pcMsg3_01,
    pcMsg3_01,
    pcMsg3_01,
    pcMsg3_01,
    pcMsg3_01,
    pcMsg3_01,
    pcMsg3_01,
    pcMsg3_01,
    pcMsg3_01,
    pcMsg3_01,
    pcMsg3_01,
    pcMsg3_01,
    pcMsg3_01,
    pcMsg3_01,
    pcMsg3_01,
    pcMsg3_01,
    pcMsg3_01,
    pcMsg3_01,
    pcMsg3_01,
    pcMsg3_01,
    pcMsg3_01,
    pcMsg3_01,
    pcMsg3_01,
};

ccEvMsgData pcMsg4_00[1] = {
    { 0x100, 0, "Yo yo!\0Are ya havin' fun?\0\0" },
};

ccEvMsgData pcMsg4_10[1] = {
    { 0, 0, "Hey! You're not the sorceress!\0I was fooled by your red color.\0Sorry, but I'll be on my way now.\0" },
};

ccEvMsgData pcMsg4_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg4_01[1] = {
    { 0, 0, "This game is soooo awesome!!\0What? No, I'm not one of the\0programmers. =-)\0" },
};

ccEvMsgData pcMsg4_11[1] = {
    { 0, 0, "This game rocks!\0The story and design is the bomb!\0\0" },
};

ccEvMsgData pcMsg4_21[1] = {
    { 0, 0, "Say hi to Piros for me.\0\0\0" },
};

ccEvMsgData pcMsg4_02[1] = {
    { 0, 0, "The random area selector is\0totally awesome!\0It's such a thrill!\0" },
};

ccEvMsgData pcMsg4_12[2] = {
    { 0x1, 0, "I went on a journey with this girl\0last time and it felt so real, man.\0\0" },
    { 0, 0, "It's like destiny that we met.\0\0\0" },
};

ccEvMsgData pcMsg4_22[2] = {
    { 0x1, 0, "I got this weird rash last week.\0I went to the doctor's and it was\0an insect bite.\0" },
    { 0, 0, "Careful where you go, man.\0\0\0" },
};

ccEvMsgData pcMsg4_03[1] = {
    { 0, 0, "The server crashed?\0Don't matter to me.\0That's just fine!!\0" },
};

ccEvMsgData pcMsg4_13[1] = {
    { 0, 0, "It's exciting because of the fact\0that the server crashes.\0Don't you get it, man?!\0" },
};

ccEvMsgData pcMsg4_23[1] = {
    { 0, 0, "I'm so screwed.\0My homework's piling up but\0I'd rather play \"The World\"...\0" },
};

ccEvMsgData pcMsg4_04[1] = {
    { 0, 0, "Whoohoo! \x83\xA9 server is open!\0Things are going to get\0interesting!\0" },
};

ccEvMsgData pcMsg4_14[1] = {
    { 0, 0, "Whoohoo! \x83\xA9 server is open!\0Things are going to get\0interesting!\0" },
};

ccEvMsgData pcMsg4_24[1] = {
    { 0, 0, "Whoohoo! \x83\xA9 server is open!\0Things are going to get\0interesting!\0" },
};

ccEvMsgData pcMsg4_05[1] = {
    { 0, 0, "Yeah, sounds like things are bad.\0But hey, it's part of the fun!\0\0" },
};

ccEvMsgData pcMsg4_15[1] = {
    { 0, 0, "Yeah, sounds like things are bad.\0But hey, it's part of the fun!\0\0" },
};

ccEvMsgData pcMsg4_25[1] = {
    { 0, 0, "Yeah, sounds like things are bad.\0But hey, it's part of the fun!\0\0" },
};

ccEvMsgData pcMsg4_06[1] = {
    { 0, 0, "Virus? Hackers?\0Who cares!?\0Just makes it more interesting!!\0" },
};

ccEvMsgData pcMsg4_16[1] = {
    { 0, 0, "Virus? Hackers?\0Who cares!?\0Just makes it more interesting!!\0" },
};

ccEvMsgData pcMsg4_26[1] = {
    { 0, 0, "Virus? Hackers?\0Who cares!?\0Just makes it more interesting!!\0" },
};

ccEvMsgData pcMsg4_07[1] = {
    { 0, 0, "The more people that play, the\0more fun this game gets.\0\0" },
};

ccEvMsgData pcMsg4_17[1] = {
    { 0, 0, "The more people that play, the\0more fun this game gets.\0\0" },
};

ccEvMsgData pcMsg4_27[1] = {
    { 0, 0, "The more people that play, the\0more fun this game gets.\0\0" },
};

ccEvMsgData* pcMsg4[48] = {
    pcMsg4_00,
    pcMsg4_10,
    pcMsg4_20,
    pcMsg4_01,
    pcMsg4_11,
    pcMsg4_21,
    pcMsg4_02,
    pcMsg4_12,
    pcMsg4_22,
    pcMsg4_03,
    pcMsg4_13,
    pcMsg4_23,
    pcMsg4_04,
    pcMsg4_14,
    pcMsg4_24,
    pcMsg4_05,
    pcMsg4_15,
    pcMsg4_25,
    pcMsg4_06,
    pcMsg4_16,
    pcMsg4_26,
    pcMsg4_07,
    pcMsg4_17,
    pcMsg4_27,
    pcMsg4_01,
    pcMsg4_01,
    pcMsg4_01,
    pcMsg4_01,
    pcMsg4_01,
    pcMsg4_01,
    pcMsg4_01,
    pcMsg4_01,
    pcMsg4_01,
    pcMsg4_01,
    pcMsg4_01,
    pcMsg4_01,
    pcMsg4_01,
    pcMsg4_01,
    pcMsg4_01,
    pcMsg4_01,
    pcMsg4_01,
    pcMsg4_01,
    pcMsg4_01,
    pcMsg4_01,
    pcMsg4_01,
    pcMsg4_01,
    pcMsg4_01,
    pcMsg4_01,
};

ccEvMsgData pcMsg5_00[1] = {
    { 0x100, 0, "......\0\0\0" },
};

ccEvMsgData pcMsg5_10[1] = {
    { 0, 0, "Uh....it's......star...ting to\0...slow...down ag....ain....\0T...alk...to....you...la....ter.\0" },
};

ccEvMsgData pcMsg5_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg5_01[3] = {
    { 0x1, 0, ".........\0\0\0" },
    { 0x1, 0, ".........\0\0\0" },
    { 0, 0, "... Sorry... slow connection...\0\0\0" },
};

ccEvMsgData pcMsg5_11[3] = {
    { 0x1, 0, ".........\0\0\0" },
    { 0x1, 0, ".........\0\0\0" },
    { 0, 0, "Hey, this is supposed to be\0broadband...\0\0" },
};

ccEvMsgData pcMsg5_21[3] = {
    { 0x1, 0, ".........\0\0\0" },
    { 0x1, 0, ".........\0\0\0" },
    { 0, 0, "Can... I help... you?\0Sorry... it's about... to...\0crash... again...\0" },
};

ccEvMsgData pcMsg5_02[3] = {
    { 0x1, 0, ".........\0\0\0" },
    { 0x1, 0, ".........\0\0\0" },
    { 0, 0, "...My connection... is so slow...\0...Don't... talk to me...\0...too... much...\0" },
};

ccEvMsgData pcMsg5_12[3] = {
    { 0x1, 0, ".........\0\0\0" },
    { 0x1, 0, ".........\0\0\0" },
    { 0, 0, "Um... wait...\0Can... you see... me?\0This is... so... slow...\0" },
};

ccEvMsgData pcMsg5_22[3] = {
    { 0x1, 0, ".........\0\0\0" },
    { 0x1, 0, ".........\0\0\0" },
    { 0, 0, "What... does... PING... 3000\0mean...?\0\0" },
};

ccEvMsgData pcMsg5_03[3] = {
    { 0x1, 0, ".........\0\0\0" },
    { 0x1, 0, ".........\0\0\0" },
    { 0, 0, "...the server crashed...?\0Happens to me... every day...\0...hahahahaha... =(\0" },
};

ccEvMsgData pcMsg5_13[3] = {
    { 0x1, 0, ".........\0\0\0" },
    { 0x1, 0, ".........\0\0\0" },
    { 0, 0, "Uh... sorry...\0It froze.... so I had... to...\0reboot...\0" },
};

ccEvMsgData pcMsg5_23[3] = {
    { 0x1, 0, ".........\0\0\0" },
    { 0x1, 0, ".........\0\0\0" },
    { 0, 0, "Do I... look... like I'm...\0walking... normally...? It looks\0like... I'm... warping...\0" },
};

ccEvMsgData pcMsg5_04[3] = {
    { 0x1, 0, ".........\0\0\0" },
    { 0x1, 0, ".........\0\0\0" },
    { 0, 0, "...\x83\xA9 server... is open...\0...took me... 20 mins...\0...to get that... mail...\0" },
};

ccEvMsgData pcMsg5_14[3] = {
    { 0x1, 0, ".........\0\0\0" },
    { 0x1, 0, ".........\0\0\0" },
    { 0, 0, "...\x83\xA9 server... is open...\0...took me... 20 mins...\0...to get that... mail...\0" },
};

ccEvMsgData pcMsg5_24[3] = {
    { 0x1, 0, ".........\0\0\0" },
    { 0x1, 0, ".........\0\0\0" },
    { 0, 0, "...\x83\xA9 server... is open...\0...took me... 20 mins...\0...to get that... mail...\0" },
};

ccEvMsgData pcMsg5_05[1] = {
    { 0, 0, "...kind of... crazy...\0\0\0" },
};

ccEvMsgData pcMsg5_15[1] = {
    { 0, 0, "...kind of... crazy...\0\0\0" },
};

ccEvMsgData pcMsg5_25[1] = {
    { 0, 0, "...kind of... crazy...\0\0\0" },
};

ccEvMsgData pcMsg5_06[1] = {
    { 0, 0, "...hackers are... petty scary...\0\0\0" },
};

ccEvMsgData pcMsg5_16[1] = {
    { 0, 0, "...hackers are... petty scary...\0\0\0" },
};

ccEvMsgData pcMsg5_26[1] = {
    { 0, 0, "...hackers are... petty scary...\0\0\0" },
};

ccEvMsgData pcMsg5_07[1] = {
    { 0, 0, "I can't believe how great it\0feels to talk at this speed!\0I'm free at last!!\0" },
};

ccEvMsgData pcMsg5_17[1] = {
    { 0, 0, "I can't believe how great it\0feels to talk at this speed!\0I'm free at last!!\0" },
};

ccEvMsgData pcMsg5_27[1] = {
    { 0, 0, "I can't believe how great it\0feels to talk at this speed!\0I'm free at last!!\0" },
};

ccEvMsgData* pcMsg5[48] = {
    pcMsg5_00,
    pcMsg5_10,
    pcMsg5_20,
    pcMsg5_01,
    pcMsg5_11,
    pcMsg5_21,
    pcMsg5_02,
    pcMsg5_12,
    pcMsg5_22,
    pcMsg5_03,
    pcMsg5_13,
    pcMsg5_23,
    pcMsg5_04,
    pcMsg5_14,
    pcMsg5_24,
    pcMsg5_05,
    pcMsg5_15,
    pcMsg5_25,
    pcMsg5_06,
    pcMsg5_16,
    pcMsg5_26,
    pcMsg5_07,
    pcMsg5_17,
    pcMsg5_27,
    pcMsg5_01,
    pcMsg5_01,
    pcMsg5_01,
    pcMsg5_01,
    pcMsg5_01,
    pcMsg5_01,
    pcMsg5_01,
    pcMsg5_01,
    pcMsg5_01,
    pcMsg5_01,
    pcMsg5_01,
    pcMsg5_01,
    pcMsg5_01,
    pcMsg5_01,
    pcMsg5_01,
    pcMsg5_01,
    pcMsg5_01,
    pcMsg5_01,
    pcMsg5_01,
    pcMsg5_01,
    pcMsg5_01,
    pcMsg5_01,
    pcMsg5_01,
    pcMsg5_01,
};

ccEvMsgData pcMsg6_00[1] = {
    { 0x100, 0, "Morning!\0What's up?\0\0" },
};

ccEvMsgData pcMsg6_10[1] = {
    { 0, 0, "Hey! I just got an email from\0Ushiwaka. Gotta go.\0\0" },
};

ccEvMsgData pcMsg6_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg6_01[1] = {
    { 0, 0, "Heavy Axemen are so slow!\0I should have been a Twin Blade.\0\0" },
};

ccEvMsgData pcMsg6_11[1] = {
    { 0, 0, "Come to think of it,\0Benkei used a spear, not an ax...\0I'm gonna redo my character.\0" },
};

ccEvMsgData pcMsg6_21[1] = {
    { 0, 0, "Are you gonna give me that item?\0I'm Benkei; you know\0I collect weapons, right?\0" },
};

ccEvMsgData pcMsg6_02[1] = {
    { 0, 0, "Heavy Axemen are so slow!\0I should have been a Twin Blade.\0\0" },
};

ccEvMsgData pcMsg6_12[1] = {
    { 0, 0, "I have a friend named Ushiwaka and\0He is just SO cool. Wish I could\0be like him.\0" },
};

ccEvMsgData pcMsg6_22[1] = {
    { 0, 0, "Lots of people give me items,\0but they're all useless.\0\0" },
};

ccEvMsgData pcMsg6_03[2] = {
    { 0x1, 0, "Attacks are useless against\0ghosts.\0\0" },
    { 0, 0, "I should've got some magic...\0\0\0" },
};

ccEvMsgData pcMsg6_13[1] = {
    { 0, 0, "When I talked to Hayate, he said\0that the Heavy Axeman's cool.\0Yeah, he's got power, but...\0" },
};

ccEvMsgData pcMsg6_23[1] = {
    { 0, 0, "I got a great one from a treasure box,\0but I had to leave it in storage\0\x81" "ecuz I couldn't carry anymore.\0" },
};

ccEvMsgData pcMsg6_04[2] = {
    { 0x1, 0, "High \"Body\" tolerance can't\0defend against sleep and charm...\0\0" },
    { 0, 0, "Just wish my \"Spirit\" tolerance\0will go up...\0\0" },
};

ccEvMsgData pcMsg6_14[2] = {
    { 0x1, 0, "High \"Body\" tolerance can't\0defend against sleep and charm...\0\0" },
    { 0, 0, "Just wish my \"Spirit\" tolerance\0will go up...\0\0" },
};

ccEvMsgData pcMsg6_24[2] = {
    { 0x1, 0, "High \"Body\" tolerance can't\0defend against sleep and charm...\0\0" },
    { 0, 0, "Just wish my \"Spirit\" tolerance\0will go up...\0\0" },
};

ccEvMsgData pcMsg6_05[2] = {
    { 0x1, 0, "I got all \"Fire\" Element armor,\0\0\0" },
    { 0, 0, "but it was useless against the\0Dalaigon... maybe I'll increase\0\"Water\" Element this time...\0" },
};

ccEvMsgData pcMsg6_15[2] = {
    { 0x1, 0, "I got all \"Fire\" Element armor,\0\0\0" },
    { 0, 0, "but it was useless against the\0Dalaigon... maybe I'll increase\0\"Water\" Element this time...\0" },
};

ccEvMsgData pcMsg6_25[2] = {
    { 0x1, 0, "I got all \"Fire\" Element armor,\0\0\0" },
    { 0, 0, "but it was useless against the\0Dalaigon... maybe I'll increase\0\"Water\" Element this time...\0" },
};

ccEvMsgData pcMsg6_06[2] = {
    { 0x1, 0, "I got all the attack skills, but\0couldn't heal anyone so we quit.\0\0" },
    { 0, 0, "You really need to be able to\0heal.\0\0" },
};

ccEvMsgData pcMsg6_16[2] = {
    { 0x1, 0, "I got all the attack skills, but\0couldn't heal anyone so we quit.\0\0" },
    { 0, 0, "You really need to be able to\0heal.\0\0" },
};

ccEvMsgData pcMsg6_26[2] = {
    { 0x1, 0, "I got all the attack skills, but\0couldn't heal anyone so we quit.\0\0" },
    { 0, 0, "You really need to be able to\0heal.\0\0" },
};

ccEvMsgData pcMsg6_07[1] = {
    { 0, 0, "Heavy Axeman are slow, but\0they sure are dependable.\0\0" },
};

ccEvMsgData pcMsg6_17[1] = {
    { 0, 0, "Heavy Axeman are slow, but\0they sure are dependable.\0\0" },
};

ccEvMsgData pcMsg6_27[1] = {
    { 0, 0, "Heavy Axeman are slow, but\0they sure are dependable.\0\0" },
};

ccEvMsgData* pcMsg6[48] = {
    pcMsg6_00,
    pcMsg6_10,
    pcMsg6_20,
    pcMsg6_01,
    pcMsg6_11,
    pcMsg6_21,
    pcMsg6_02,
    pcMsg6_12,
    pcMsg6_22,
    pcMsg6_03,
    pcMsg6_13,
    pcMsg6_23,
    pcMsg6_04,
    pcMsg6_14,
    pcMsg6_24,
    pcMsg6_05,
    pcMsg6_15,
    pcMsg6_25,
    pcMsg6_06,
    pcMsg6_16,
    pcMsg6_26,
    pcMsg6_07,
    pcMsg6_17,
    pcMsg6_27,
    pcMsg6_01,
    pcMsg6_01,
    pcMsg6_01,
    pcMsg6_01,
    pcMsg6_01,
    pcMsg6_01,
    pcMsg6_01,
    pcMsg6_01,
    pcMsg6_01,
    pcMsg6_01,
    pcMsg6_01,
    pcMsg6_01,
    pcMsg6_01,
    pcMsg6_01,
    pcMsg6_01,
    pcMsg6_01,
    pcMsg6_01,
    pcMsg6_01,
    pcMsg6_01,
    pcMsg6_01,
    pcMsg6_01,
    pcMsg6_01,
    pcMsg6_01,
    pcMsg6_01,
};

ccEvMsgData pcMsg7_00[1] = {
    { 0x100, 0, "Good evening.\0How are you?\0\0" },
};

ccEvMsgData pcMsg7_10[1] = {
    { 0, 0, "...? Do I hear a cry for help?!\0The beautiful Twin Blade Hayate\0is on her way. Just you wait!\0" },
};

ccEvMsgData pcMsg7_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg7_01[1] = {
    { 0, 0, "Aren't Twin Blades weak?\0I should have picked Heavy Blade.\0\0" },
};

ccEvMsgData pcMsg7_11[2] = {
    { 0x1, 0, "Roaring Twin Blade... Hayate Beam!\0Now you must deal with me, the\0beautiful warrior princess, Hayate!\0" },
    { 0, 0, "Oh...! How long have you been\0standing there?!\0\0" },
};

ccEvMsgData pcMsg7_21[2] = {
    { 0x1, 0, "Hey wait a sec! I've never seen\0that weapon before!\0\0" },
    { 0, 0, "Oh... wait. I have it... don't\0you wish you had something more\0powerful?\0" },
};

ccEvMsgData pcMsg7_02[1] = {
    { 0, 0, "Aren't Twin Blades weak? Should\0have picked a Heavy Blade.\0\0" },
};

ccEvMsgData pcMsg7_12[2] = {
    { 0x1, 0, "I wanna make an impact when\0I make an appearance...\0\0" },
    { 0, 0, "But I gotta level up before I try\0anything stupid... Otherwise,\0it'll be embarrassing.\0" },
};

ccEvMsgData pcMsg7_22[2] = {
    { 0x1, 0, "Hey wait a sec! I've never seen\0that weapon before!\0\0" },
    { 0, 0, "Where did you get it? I want one\0too. Hahaha.\0\0" },
};

ccEvMsgData pcMsg7_03[2] = {
    { 0x1, 0, "Magic skills never work too well\0on Golems...\0\0" },
    { 0, 0, "I should've beefed up on attack\0skills.\0\0" },
};

ccEvMsgData pcMsg7_13[1] = {
    { 0, 0, "When I was talking to Benkei, we\0were both envious of each other's\0job class...\0" },
};

ccEvMsgData pcMsg7_23[2] = {
    { 0x1, 0, "Hey! Did you get a new weapon?\0\0\0" },
    { 0, 0, "How did you get so many weapons\0in such a short time?!\0\0" },
};

ccEvMsgData pcMsg7_04[2] = {
    { 0x1, 0, "Even with high spirit tolerance,\0I'm still wide open to poison and\0paralysis.\0" },
    { 0, 0, "Argh! What should I do to\0increase body tolerance?\0\0" },
};

ccEvMsgData pcMsg7_14[2] = {
    { 0x1, 0, "Even with high spirit tolerance,\0I'm still wide open to poison and\0paralysis.\0" },
    { 0, 0, "Argh! What should I do to\0increase body tolerance?\0\0" },
};

ccEvMsgData pcMsg7_24[2] = {
    { 0x1, 0, "Even with high spirit tolerance,\0I'm still wide open to poison and\0paralysis.\0" },
    { 0, 0, "Argh! What should I do to\0increase body tolerance?\0\0" },
};

ccEvMsgData pcMsg7_05[2] = {
    { 0x1, 0, "Damn!!\0Attacks with skills from \"Water\"\0Element armors were useless...\0" },
    { 0, 0, "...against the Hydrosaurus!\0I'm going back with \"Fire\"\0Element for revenge.\0" },
};

ccEvMsgData pcMsg7_15[2] = {
    { 0x1, 0, "Damn!!\0Attacks with skills from \"Water\"\0Element armors were useless...\0" },
    { 0, 0, "...against the Hydrosaurus!\0I'm going back with \"Fire\"\0Element for revenge.\0" },
};

ccEvMsgData pcMsg7_25[2] = {
    { 0x1, 0, "Damn!!\0Attacks with skills from \"Water\"\0Element armors were useless...\0" },
    { 0, 0, "...against the Hydrosaurus!\0I'm going back with \"Fire\"\0Element for revenge.\0" },
};

ccEvMsgData pcMsg7_06[2] = {
    { 0x1, 0, "I had plenty of healing skills,\0but they ganged up on us and it\0was GAME OVER...\0" },
    { 0, 0, "Just goes to show, you need\0some kind of attack skills that\0kick some major butt.\0" },
};

ccEvMsgData pcMsg7_16[2] = {
    { 0x1, 0, "I had plenty of healing skills,\0but they ganged up on us and it\0was GAME OVER...\0" },
    { 0, 0, "Just goes to show, you need\0some kind of attack skills that\0kick some major butt.\0" },
};

ccEvMsgData pcMsg7_26[2] = {
    { 0x1, 0, "I had plenty of healing skills,\0but they ganged up on us and it\0was GAME OVER...\0" },
    { 0, 0, "Just goes to show, you need\0some kind of attack skills that\0kick some major butt.\0" },
};

ccEvMsgData pcMsg7_07[1] = {
    { 0, 0, "Twin Blades are weak, but they\0got speed!\0\0" },
};

ccEvMsgData pcMsg7_17[1] = {
    { 0, 0, "Twin Blades are weak, but they\0got speed!\0\0" },
};

ccEvMsgData pcMsg7_27[1] = {
    { 0, 0, "Twin Blades are weak, but they\0got speed!\0\0" },
};

ccEvMsgData* pcMsg7[48] = {
    pcMsg7_00,
    pcMsg7_10,
    pcMsg7_20,
    pcMsg7_01,
    pcMsg7_11,
    pcMsg7_21,
    pcMsg7_02,
    pcMsg7_12,
    pcMsg7_22,
    pcMsg7_03,
    pcMsg7_13,
    pcMsg7_23,
    pcMsg7_04,
    pcMsg7_14,
    pcMsg7_24,
    pcMsg7_05,
    pcMsg7_15,
    pcMsg7_25,
    pcMsg7_06,
    pcMsg7_16,
    pcMsg7_26,
    pcMsg7_07,
    pcMsg7_17,
    pcMsg7_27,
    pcMsg7_01,
    pcMsg7_01,
    pcMsg7_01,
    pcMsg7_01,
    pcMsg7_01,
    pcMsg7_01,
    pcMsg7_01,
    pcMsg7_01,
    pcMsg7_01,
    pcMsg7_01,
    pcMsg7_01,
    pcMsg7_01,
    pcMsg7_01,
    pcMsg7_01,
    pcMsg7_01,
    pcMsg7_01,
    pcMsg7_01,
    pcMsg7_01,
    pcMsg7_01,
    pcMsg7_01,
    pcMsg7_01,
    pcMsg7_01,
    pcMsg7_01,
    pcMsg7_01,
};

ccEvMsgData pcMsg8_00[1] = {
    { 0x100, 0, "Wassup!\0\0\0" },
};

ccEvMsgData pcMsg8_10[1] = {
    { 0, 0, "You like gossip, don'cha? Well,\0just hold on 'cuz I'm gonna get\0some really juicy info in a bit.\0" },
};

ccEvMsgData pcMsg8_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg8_01[2] = {
    { 0x1, 0, "Ain't it different with W3 at full\0blast? I thought even the patch\0wouldn't fix it.\0" },
    { 0, 0, "CC does a pretty good job\0though.\0\0" },
};

ccEvMsgData pcMsg8_11[1] = {
    { 0, 0, "That's so intense!\0For me, that's like a 100 HIT combo.\0\0" },
};

ccEvMsgData pcMsg8_21[1] = {
    { 0, 0, "I dunno about the next prez.\0Seems like he knows what's up,\0but I doubt he can fix the GDO prob.\0" },
};

ccEvMsgData pcMsg8_02[2] = {
    { 0x1, 0, "The \x83\xB0 guy who was against the \0two, Azure Sky and Sea...\0\0" },
    { 0, 0, "I heard he be all worked up.\0Well it's just a rumor.\0\0" },
};

ccEvMsgData pcMsg8_12[2] = {
    { 0x1, 0, "Did you read Game Weekly?\0That sucks! That's why I hate the\0BQ Gen.\0" },
    { 0, 0, "That's what happens when you\0keep shooting beams at people.\0\0" },
};

ccEvMsgData pcMsg8_22[1] = {
    { 0, 0, "The head of Jyoto Elec. was\0mugged again. Well, what retard\0carries around $1 million in his wallet?!\0" },
};

ccEvMsgData pcMsg8_03[1] = {
    { 0, 0, "That thing from before...\0I heard a couple of guys on the\0maintenance crew got popped.\0" },
};

ccEvMsgData pcMsg8_13[1] = {
    { 0, 0, "So what else is going on?\0Are you starting to rake in the dough?!\0Yeah, I bet you are.\0" },
};

ccEvMsgData pcMsg8_23[1] = {
    { 0, 0, "Madame Cobalt doesn't look\095 at all! I guess all that surgery\0paid off...\0" },
};

ccEvMsgData pcMsg8_04[2] = {
    { 0x1, 0, "If \x83\xA9 is open, that must mean they\0tightened up on the NEL. Hey, it\0goes on sale in 2 months.\0" },
    { 0, 0, "No matter how well you know PA,\0they wouldn't start early with a\0J only, would they?\0" },
};

ccEvMsgData pcMsg8_14[2] = {
    { 0x1, 0, "If \x83\xA9 is open, that must mean they\0tightened up on the NEL. Hey, it\0goes on sale in 2 months.\0" },
    { 0, 0, "No matter how well you know PA,\0they wouldn't start early with a\0J only, would they?\0" },
};

ccEvMsgData pcMsg8_24[2] = {
    { 0x1, 0, "If \x83\xA9 is open, that must mean they\0tightened up on the NEL. Hey, it\0goes on sale in 2 months.\0" },
    { 0, 0, "No matter how well you know PA,\0they wouldn't start early with a\0J Only, would they?\0" },
};

ccEvMsgData pcMsg8_05[2] = {
    { 0x1, 0, "It's like, there's some spooky\0folks behind CC Corp., but aren't\0more than half with W anyway?\0" },
    { 0, 0, "They don't mix very good with\0'white badges'. I bet 2 or 3 got\0the hook...\0" },
};

ccEvMsgData pcMsg8_15[2] = {
    { 0x1, 0, "It's like, there's some spooky\0folks behind CC Corp., but aren't\0more than half with W anyway?\0" },
    { 0, 0, "They don't mix very good with\0'white badges'. I bet 2 or 3 got\0the hook...\0" },
};

ccEvMsgData pcMsg8_25[2] = {
    { 0x1, 0, "It's like, there's some spooky\0folks behind CC Corp., but aren't\0more than half with W anyway?\0" },
    { 0, 0, "They don't mix very good with\0'white badges'. I bet 2 or 3 got\0the hook...\0" },
};

ccEvMsgData pcMsg8_06[2] = {
    { 0x1, 0, "Security must be crying their\0eyes out, what with PD and\0Ice wiped out...\0" },
    { 0, 0, "I bet they reminisce about the\0days of firewalls...\0\0" },
};

ccEvMsgData pcMsg8_16[2] = {
    { 0x1, 0, "Security must be crying their\0eyes out, what with PD and\0Ice wiped out...\0" },
    { 0, 0, "I bet they reminisce about the\0days of firewalls...\0\0" },
};

ccEvMsgData pcMsg8_26[2] = {
    { 0x1, 0, "Security must be crying their\0eyes out, what with PD and\0Ice wiped out...\0" },
    { 0, 0, "I bet they reminisce about the\0days of firewalls...\0\0" },
};

ccEvMsgData pcMsg8_07[1] = {
    { 0, 0, "So, a fracto merger?\0I thought so...\0\0" },
};

ccEvMsgData pcMsg8_17[1] = {
    { 0, 0, "So, a fracto merger?\0I thought so...\0\0" },
};

ccEvMsgData pcMsg8_27[1] = {
    { 0, 0, "So, a fracto merger?\0I thought so...\0\0" },
};

ccEvMsgData* pcMsg8[45] = {
    pcMsg8_00,
    pcMsg8_10,
    pcMsg8_20,
    pcMsg8_01,
    pcMsg8_11,
    pcMsg8_21,
    pcMsg8_02,
    pcMsg8_12,
    pcMsg8_22,
    pcMsg8_03,
    pcMsg8_13,
    pcMsg8_23,
    pcMsg8_04,
    pcMsg8_14,
    pcMsg8_24,
    pcMsg8_05,
    pcMsg8_15,
    pcMsg8_25,
    pcMsg8_06,
    pcMsg8_16,
    pcMsg8_26,
    pcMsg8_07,
    pcMsg8_17,
    pcMsg8_27,
    pcMsg8_01,
    pcMsg8_01,
    pcMsg8_01,
    pcMsg8_01,
    pcMsg8_01,
    pcMsg8_01,
    pcMsg8_01,
    pcMsg8_01,
    pcMsg8_01,
    pcMsg8_01,
    pcMsg8_01,
    pcMsg8_01,
    pcMsg8_01,
    pcMsg8_01,
    pcMsg8_01,
    pcMsg8_01,
    pcMsg8_01,
    pcMsg8_01,
    pcMsg8_01,
    pcMsg8_01,
    pcMsg8_01,
};

ccEvMsgData pcMsg9_00[1] = {
    { 0x100, 0, "How are you doing?\0\0\0" },
};

ccEvMsgData pcMsg9_10[1] = {
    { 0, 0, "I turn my back for a sec to chat,\0and my mailbox is full... Hold on,\0let me sort everything out.\0" },
};

ccEvMsgData pcMsg9_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg9_01[1] = {
    { 0, 0, "I just started this game and\0finally I'm getting the hang of\0it.\0" },
};

ccEvMsgData pcMsg9_11[1] = {
    { 0, 0, "Hope I make a hundred friends.\0\0\0" },
};

ccEvMsgData pcMsg9_21[1] = {
    { 0, 0, "There are so many fights going\0on within my group.\0I wish we could all get along.\0" },
};

ccEvMsgData pcMsg9_02[2] = {
    { 0x1, 0, "Weren't you walking with Orca\0the other day?\0\0" },
    { 0, 0, "That's quite impressive, to\0know such a celebrity.\0\0" },
};

ccEvMsgData pcMsg9_12[2] = {
    { 0x1, 0, "Um... if you know Orca, you must\0also know Balmung?\0\0" },
    { 0, 0, "Um... do you think you can introduce\0me to them?\0\0" },
};

ccEvMsgData pcMsg9_22[2] = {
    { 0x1, 0, "I think my cousin hates me.\0Pretty sad, huh?\0\0" },
    { 0, 0, "But I'm going to pull through this.\0I'm not giving up.\0\0" },
};

ccEvMsgData pcMsg9_03[1] = {
    { 0, 0, "Were you all right when the game\0crashed?\0\0" },
};

ccEvMsgData pcMsg9_13[1] = {
    { 0, 0, "My goal is to have 100 friends!\0I'm at 38 now, so I have 62 left\0to go!\0" },
};

ccEvMsgData pcMsg9_23[2] = {
    { 0x1, 0, "I found out later that the server\0crashed.  I was on the phone at\0the time, so that saved me.\0" },
    { 0, 0, "I owe my friend one!\0\0\0" },
};

ccEvMsgData pcMsg9_04[1] = {
    { 0, 0, "Isn't it great that \x83\xA9 server\0is back online?\0\0" },
};

ccEvMsgData pcMsg9_14[1] = {
    { 0, 0, "Isn't it great that \x83\xA9 server\0is back online?\0\0" },
};

ccEvMsgData pcMsg9_24[1] = {
    { 0, 0, "Isn't is great that \x83\xA9 server\0is back online?\0\0" },
};

ccEvMsgData pcMsg9_05[1] = {
    { 0, 0, "I came, but the server's messed\0up so I don't think I'll go to\0any areas...\0" },
};

ccEvMsgData pcMsg9_15[1] = {
    { 0, 0, "I came, but the server's messed\0up so I don't think I'll go to\0any areas...\0" },
};

ccEvMsgData pcMsg9_25[1] = {
    { 0, 0, "I came, but the server's messed\0up so I don't think I'll go to\0any areas...\0" },
};

ccEvMsgData pcMsg9_06[1] = {
    { 0, 0, "I can't believe these hackers...\0Going around spreading viruses...\0\0" },
};

ccEvMsgData pcMsg9_16[1] = {
    { 0, 0, "I can't believe these hackers...\0Going around spreading viruses...\0\0" },
};

ccEvMsgData pcMsg9_26[1] = {
    { 0, 0, "I can't believe these hackers...\0Going around spreading viruses...\0\0" },
};

ccEvMsgData pcMsg9_07[1] = {
    { 0, 0, "I'm glad the servers are doing\0pretty good.\0\0" },
};

ccEvMsgData pcMsg9_17[1] = {
    { 0, 0, "I'm glad the servers are doing\0pretty good.\0\0" },
};

ccEvMsgData pcMsg9_27[1] = {
    { 0, 0, "I'm glad the servers are doing\0pretty good.\0\0" },
};

ccEvMsgData* pcMsg9[48] = {
    pcMsg9_00,
    pcMsg9_10,
    pcMsg9_20,
    pcMsg9_01,
    pcMsg9_11,
    pcMsg9_21,
    pcMsg9_02,
    pcMsg9_12,
    pcMsg9_22,
    pcMsg9_03,
    pcMsg9_13,
    pcMsg9_23,
    pcMsg9_04,
    pcMsg9_14,
    pcMsg9_24,
    pcMsg9_05,
    pcMsg9_15,
    pcMsg9_25,
    pcMsg9_06,
    pcMsg9_16,
    pcMsg9_26,
    pcMsg9_07,
    pcMsg9_17,
    pcMsg9_27,
    pcMsg9_01,
    pcMsg9_01,
    pcMsg9_01,
    pcMsg9_01,
    pcMsg9_01,
    pcMsg9_01,
    pcMsg9_01,
    pcMsg9_01,
    pcMsg9_01,
    pcMsg9_01,
    pcMsg9_01,
    pcMsg9_01,
    pcMsg9_01,
    pcMsg9_01,
    pcMsg9_01,
    pcMsg9_01,
    pcMsg9_01,
    pcMsg9_01,
    pcMsg9_01,
    pcMsg9_01,
    pcMsg9_01,
    pcMsg9_01,
    pcMsg9_01,
    pcMsg9_01,
};

ccEvMsgData pcMsg10_00[1] = {
    { 0x100, 0, "Morning!\0\0\0" },
};

ccEvMsgData pcMsg10_10[1] = {
    { 0, 0, "I hope the cops don't overhear our\0conversation... Well, I'm outta\0here. Later.\0" },
};

ccEvMsgData pcMsg10_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg10_01[1] = {
    { 0, 0, "Your character is pretty cool!\0\0\0" },
};

ccEvMsgData pcMsg10_11[1] = {
    { 0, 0, "Even though it's only a game,\0this is so cool.\0I'm loving every minute of it.\0" },
};

ccEvMsgData pcMsg10_21[1] = {
    { 0, 0, "The cool ones are awesome to watch.\0\0\0" },
};

ccEvMsgData pcMsg10_02[2] = {
    { 0x1, 0, "I've seen these 2 really cool\0players. I think they were called\0\"Descendants of Fianna\"...\0" },
    { 0, 0, "I'd like to see them again.\0\0\0" },
};

ccEvMsgData pcMsg10_12[1] = {
    { 0, 0, "I'm so glad there's the voice\0recognition feature now. I hated\0using the stupid keyboard.\0" },
};

ccEvMsgData pcMsg10_22[1] = {
    { 0, 0, "We train by killing.\0That's the code of\0conduct in this world..\0" },
};

ccEvMsgData pcMsg10_03[1] = {
    { 0, 0, "Something must've happened.\0\0\0" },
};

ccEvMsgData pcMsg10_13[1] = {
    { 0, 0, "Wonder if there's anything else\0I can make money off of...\0\0" },
};

ccEvMsgData pcMsg10_23[1] = {
    { 0, 0, "What else is there in\0\"The World?\"\0\0" },
};

ccEvMsgData pcMsg10_04[1] = {
    { 0, 0, "I just got obliterated.\0\x83\xA9 server is a little too strong\0for me... (TT) \0" },
};

ccEvMsgData pcMsg10_14[1] = {
    { 0, 0, "I just got obliterated.\0\x83\xA9 server is a little too strong\0for me... (TT) \0" },
};

ccEvMsgData pcMsg10_24[1] = {
    { 0, 0, "I just got obliterated.\0\x83\xA9 server is a little too strong\0for me... (TT) \0" },
};

ccEvMsgData pcMsg10_05[1] = {
    { 0, 0, "I feel kind of betrayed with\0all these problems...\0I used to like this game.\0" },
};

ccEvMsgData pcMsg10_15[1] = {
    { 0, 0, "I feel kind of betrayed with\0all these problems...\0I used to like this game.\0" },
};

ccEvMsgData pcMsg10_25[1] = {
    { 0, 0, "I feel kind of betrayed with\0all these problems...\0I used to like this game.\0" },
};

ccEvMsgData pcMsg10_06[1] = {
    { 0, 0, "They don't even know when \x83\xB6\0will be back online...\0Can't believe all this...\0" },
};

ccEvMsgData pcMsg10_16[1] = {
    { 0, 0, "They don't even know when \x83\xB6\0will be back online...\0Can't believe all this...\0" },
};

ccEvMsgData pcMsg10_26[1] = {
    { 0, 0, "They don't even know when \x83\xB6\0will be back online...\0Can't believe all this...\0" },
};

ccEvMsgData pcMsg10_07[1] = {
    { 0, 0, "Your character is pretty cool!\0...Woah, deja vu...\0\0" },
};

ccEvMsgData pcMsg10_17[1] = {
    { 0, 0, "Your character is pretty cool!\0...Woah, deja vu...\0\0" },
};

ccEvMsgData pcMsg10_27[1] = {
    { 0, 0, "Your character is pretty cool!\0...Woah, deja vu...\0\0" },
};

ccEvMsgData* pcMsg10[48] = {
    pcMsg10_00,
    pcMsg10_10,
    pcMsg10_20,
    pcMsg10_01,
    pcMsg10_11,
    pcMsg10_21,
    pcMsg10_02,
    pcMsg10_12,
    pcMsg10_22,
    pcMsg10_03,
    pcMsg10_13,
    pcMsg10_23,
    pcMsg10_04,
    pcMsg10_14,
    pcMsg10_24,
    pcMsg10_05,
    pcMsg10_15,
    pcMsg10_25,
    pcMsg10_06,
    pcMsg10_16,
    pcMsg10_26,
    pcMsg10_07,
    pcMsg10_17,
    pcMsg10_27,
    pcMsg10_01,
    pcMsg10_01,
    pcMsg10_01,
    pcMsg10_01,
    pcMsg10_01,
    pcMsg10_01,
    pcMsg10_01,
    pcMsg10_01,
    pcMsg10_01,
    pcMsg10_01,
    pcMsg10_01,
    pcMsg10_01,
    pcMsg10_01,
    pcMsg10_01,
    pcMsg10_01,
    pcMsg10_01,
    pcMsg10_01,
    pcMsg10_01,
    pcMsg10_01,
    pcMsg10_01,
    pcMsg10_01,
    pcMsg10_01,
    pcMsg10_01,
    pcMsg10_01,
};

ccEvMsgData pcMsg11_00[1] = {
    { 0x100, 0, "Y'know what?\0\0\0" },
};

ccEvMsgData pcMsg11_10[1] = {
    { 0, 0, "What? What do you want? Stop\0following me around. I'm busy.\0\0" },
};

ccEvMsgData pcMsg11_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg11_01[1] = {
    { 0, 0, "The items in this town are\0pretty lousy.\0\0" },
};

ccEvMsgData pcMsg11_11[1] = {
    { 0, 0, "There are some really annoying\0people out there.  What is up with\0Yuckey?!  She totally bugs.\0" },
};

ccEvMsgData pcMsg11_21[1] = {
    { 0, 0, "There's this teacher at school\0we all hate. Let's see how he feels\0when someone throws an eraser at him.\0" },
};

ccEvMsgData pcMsg11_02[1] = {
    { 0, 0, "The items in this town are\0pretty lousy.\0\0" },
};

ccEvMsgData pcMsg11_12[1] = {
    { 0, 0, "There's this other dude who\0talks like a yakuza.\0Bet he's a paperboy or somethin'.\0" },
};

ccEvMsgData pcMsg11_22[1] = {
    { 0, 0, "This girl asked me out.\0But she's a butter face...\0Hope I don't run into her.\0" },
};

ccEvMsgData pcMsg11_03[1] = {
    { 0, 0, "\"The World's\" servers are always\0crashing.\0\0" },
};

ccEvMsgData pcMsg11_13[1] = {
    { 0, 0, "Hey, I bet it's his fault that\0the server crashed.\0It's too weird...\0" },
};

ccEvMsgData pcMsg11_23[1] = {
    { 0, 0, "So what's happening tonight?\0\0\0" },
};

ccEvMsgData pcMsg11_04[1] = {
    { 0, 0, "They should just open all of\0them and not just \x83\xA9...\0\0" },
};

ccEvMsgData pcMsg11_14[1] = {
    { 0, 0, "They should just open all of\0them and not just \x83\xA9...\0\0" },
};

ccEvMsgData pcMsg11_24[1] = {
    { 0, 0, "They should just open all of\0them and not just \x83\xA9...\0\0" },
};

ccEvMsgData pcMsg11_05[1] = {
    { 0, 0, "I mean, you'd think they would\0hook us up with free service or\0something... really...\0" },
};

ccEvMsgData pcMsg11_15[1] = {
    { 0, 0, "I mean, you'd think they would\0hook us up with free service or\0something... really...\0" },
};

ccEvMsgData pcMsg11_25[1] = {
    { 0, 0, "I mean, you'd think they would\0hook us up with free service or\0something... really...\0" },
};

ccEvMsgData pcMsg11_06[1] = {
    { 0, 0, "They should've made sure about\0the security before this virus\0got out.\0" },
};

ccEvMsgData pcMsg11_16[1] = {
    { 0, 0, "They should've made sure about\0the security before this virus\0got out.\0" },
};

ccEvMsgData pcMsg11_26[1] = {
    { 0, 0, "They should've made sure about\0the security before this virus\0got out.\0" },
};

ccEvMsgData pcMsg11_07[1] = {
    { 0, 0, "Although I complain quite a bit,\0I still like this game you know.\0\0" },
};

ccEvMsgData pcMsg11_17[1] = {
    { 0, 0, "Although I complain quite a bit,\0I still like this game you know.\0\0" },
};

ccEvMsgData pcMsg11_27[1] = {
    { 0, 0, "Although I complain quite a bit,\0I still like this game you know.\0\0" },
};

ccEvMsgData* pcMsg11[48] = {
    pcMsg11_00,
    pcMsg11_10,
    pcMsg11_20,
    pcMsg11_01,
    pcMsg11_11,
    pcMsg11_21,
    pcMsg11_02,
    pcMsg11_12,
    pcMsg11_22,
    pcMsg11_03,
    pcMsg11_13,
    pcMsg11_23,
    pcMsg11_04,
    pcMsg11_14,
    pcMsg11_24,
    pcMsg11_05,
    pcMsg11_15,
    pcMsg11_25,
    pcMsg11_06,
    pcMsg11_16,
    pcMsg11_26,
    pcMsg11_07,
    pcMsg11_17,
    pcMsg11_27,
    pcMsg11_01,
    pcMsg11_01,
    pcMsg11_01,
    pcMsg11_01,
    pcMsg11_01,
    pcMsg11_01,
    pcMsg11_01,
    pcMsg11_01,
    pcMsg11_01,
    pcMsg11_01,
    pcMsg11_01,
    pcMsg11_01,
    pcMsg11_01,
    pcMsg11_01,
    pcMsg11_01,
    pcMsg11_01,
    pcMsg11_01,
    pcMsg11_01,
    pcMsg11_01,
    pcMsg11_01,
    pcMsg11_01,
    pcMsg11_01,
    pcMsg11_01,
    pcMsg11_01,
};

ccEvMsgData pcMsg12_00[1] = {
    { 0x100, 0, "I'm so bored.\0\0\0" },
};

ccEvMsgData pcMsg12_10[1] = {
    { 0, 0, "...Phew... I'm tired now, so I'm\0taking off. Bye.\0\0" },
};

ccEvMsgData pcMsg12_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg12_01[1] = {
    { 0, 0, "...and tired... I need sleep...\0\0\0" },
};

ccEvMsgData pcMsg12_11[2] = {
    { 0x1, 0, "Hey! That radio show's on tonight!\0\0\0" },
    { 0, 0, "You know that show, \"Talk ON\"?\0It's soooo hilarious. Talk ON!!\0Right on!\0" },
};

ccEvMsgData pcMsg12_21[2] = {
    { 0x1, 0, "Lalalala. What was that song?!\0It goes, \"lalalala...\"\0\0" },
    { 0, 0, "It's been looping in my head\0forever. But I can't remember the\0name of the song.\0" },
};

ccEvMsgData pcMsg12_02[1] = {
    { 0, 0, "...and tired... I need sleep...\0\0\0" },
};

ccEvMsgData pcMsg12_12[2] = {
    { 0x1, 0, "Speaking of radio, they read my\0fan mail over the air last weekend.\0It was awesome, man!\0" },
    { 0, 0, "Talk ON! Yeah!\0\0\0" },
};

ccEvMsgData pcMsg12_22[2] = {
    { 0x1, 0, "Lalalala... you know, THAT song?!\0You know what I'm talking about?\0\0" },
    { 0, 0, "That's the only part I can\0remember.\0\0" },
};

ccEvMsgData pcMsg12_03[1] = {
    { 0, 0, "I'm getting kinda hungry.\0I think I'll head out...\0\0" },
};

ccEvMsgData pcMsg12_13[2] = {
    { 0x1, 0, "Oh no! It's almost time for it\0to start! I'm off. See ya.\0\0" },
    { 0, 0, "Keep it ON forever, man!\0\0\0" },
};

ccEvMsgData pcMsg12_23[2] = {
    { 0x1, 0, "Lalalala...\0\0\0" },
    { 0, 0, "Oh! Now I remember!! You know,\0it's the theme song of that one\0show... what was it called???\0" },
};

ccEvMsgData pcMsg12_04[1] = {
    { 0, 0, "Damn...\0Think it's time to log off...\0\0" },
};

ccEvMsgData pcMsg12_14[1] = {
    { 0, 0, "Damn...\0Think it's time to log off...\0\0" },
};

ccEvMsgData pcMsg12_24[1] = {
    { 0, 0, "Damn...\0Think it's time to log off...\0\0" },
};

ccEvMsgData pcMsg12_05[1] = {
    { 0, 0, "Servers are flaky...\0Thinking about logging out...\0\0" },
};

ccEvMsgData pcMsg12_15[1] = {
    { 0, 0, "Servers are flaky...\0Thinking about logging out...\0\0" },
};

ccEvMsgData pcMsg12_25[1] = {
    { 0, 0, "Servers are flaky...\0Thinking about logging out...\0\0" },
};

ccEvMsgData pcMsg12_06[1] = {
    { 0, 0, "I'm glad they figured out the\0problem...\0OK, I'm going to log out now...\0" },
};

ccEvMsgData pcMsg12_16[1] = {
    { 0, 0, "I'm glad they figured out the\0problem...\0OK, I'm going to log out now...\0" },
};

ccEvMsgData pcMsg12_26[1] = {
    { 0, 0, "I'm glad they figured out the\0problem...\0OK, I'm going to log out now...\0" },
};

ccEvMsgData pcMsg12_07[1] = {
    { 0, 0, "I think it's time to leave...\0But I can't stop...\0\0" },
};

ccEvMsgData pcMsg12_17[1] = {
    { 0, 0, "I think it's time to leave...\0But I can't stop...\0\0" },
};

ccEvMsgData pcMsg12_27[1] = {
    { 0, 0, "I think it's time to leave...\0But I can't stop...\0\0" },
};

ccEvMsgData* pcMsg12[48] = {
    pcMsg12_00,
    pcMsg12_10,
    pcMsg12_20,
    pcMsg12_01,
    pcMsg12_11,
    pcMsg12_21,
    pcMsg12_02,
    pcMsg12_12,
    pcMsg12_22,
    pcMsg12_03,
    pcMsg12_13,
    pcMsg12_23,
    pcMsg12_04,
    pcMsg12_14,
    pcMsg12_24,
    pcMsg12_05,
    pcMsg12_15,
    pcMsg12_25,
    pcMsg12_06,
    pcMsg12_16,
    pcMsg12_26,
    pcMsg12_07,
    pcMsg12_17,
    pcMsg12_27,
    pcMsg12_01,
    pcMsg12_01,
    pcMsg12_01,
    pcMsg12_01,
    pcMsg12_01,
    pcMsg12_01,
    pcMsg12_01,
    pcMsg12_01,
    pcMsg12_01,
    pcMsg12_01,
    pcMsg12_01,
    pcMsg12_01,
    pcMsg12_01,
    pcMsg12_01,
    pcMsg12_01,
    pcMsg12_01,
    pcMsg12_01,
    pcMsg12_01,
    pcMsg12_01,
    pcMsg12_01,
    pcMsg12_01,
    pcMsg12_01,
    pcMsg12_01,
    pcMsg12_01,
};

ccEvMsgData pcMsg13_00[1] = {
    { 0x100, 0, "This kinda bugs me...\0\0\0" },
};

ccEvMsgData pcMsg13_10[1] = {
    { 0, 0, "So many questions in life...\0Why, why, why? That's the infinite\0question.\0" },
};

ccEvMsgData pcMsg13_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg13_01[1] = {
    { 0, 0, "There's always people here...\0What do they all do for a\0living...?\0" },
};

ccEvMsgData pcMsg13_11[1] = {
    { 0, 0, "Why am I not leveling up?\0I've fought so many enemies.\0\0" },
};

ccEvMsgData pcMsg13_21[1] = {
    { 0, 0, "Lotta ships passed by on\0this river, but now you don't\0see any. What happened?\0" },
};

ccEvMsgData pcMsg13_02[1] = {
    { 0, 0, "Orca of Azure Sea...\0I haven't seen him in a while...\0I wonder why?\0" },
};

ccEvMsgData pcMsg13_12[1] = {
    { 0, 0, "I started this at 8AM and when\0I looked at the clock, it was 8AM\0again... That's scary.\0" },
};

ccEvMsgData pcMsg13_22[1] = {
    { 0, 0, "Hey, do ya think that Balmung's\0sleeves were modeled after\0Elvis?\0" },
};

ccEvMsgData pcMsg13_03[1] = {
    { 0, 0, "It hasn't been that long since\0the server crashed... but there's\0still so many people...\0" },
};

ccEvMsgData pcMsg13_13[1] = {
    { 0, 0, "The day the server crashed,\0my relationship also crashed.\0\0" },
};

ccEvMsgData pcMsg13_23[1] = {
    { 0, 0, "Hey, do Grunties eat\0Grunty veggies raw?\0Oh man...?!\0" },
};

ccEvMsgData pcMsg13_04[1] = {
    { 0, 0, "They opened up \x83\xA9 server, but\0when are they opening \x83\xB0 and \x83\xB6?\0\0" },
};

ccEvMsgData pcMsg13_14[1] = {
    { 0, 0, "They opened up \x83\xA9 server, but\0when are they opening \x83\xB0 and \x83\xB6?\0\0" },
};

ccEvMsgData pcMsg13_24[1] = {
    { 0, 0, "They opened up \x83\xA9 server, but\0when are they opening \x83\xB0 and \x83\xB6?\0\0" },
};

ccEvMsgData pcMsg13_05[1] = {
    { 0, 0, "Why do they keep having server\0problems...?\0\0" },
};

ccEvMsgData pcMsg13_15[1] = {
    { 0, 0, "Why do they keep having server\0problems...?\0\0" },
};

ccEvMsgData pcMsg13_25[1] = {
    { 0, 0, "Why do they keep having server\0problems...?\0\0" },
};

ccEvMsgData pcMsg13_06[1] = {
    { 0, 0, "With the virus still around, why\0are there still so many people\0here?\0" },
};

ccEvMsgData pcMsg13_16[1] = {
    { 0, 0, "With the virus still around, why\0are there still so many people\0here?\0" },
};

ccEvMsgData pcMsg13_26[1] = {
    { 0, 0, "With the virus still around, why\0are there still so many people\0here?\0" },
};

ccEvMsgData pcMsg13_07[1] = {
    { 0, 0, "It feels like there's something\0different... wonder what happened\0in \"The World?\"\0" },
};

ccEvMsgData pcMsg13_17[1] = {
    { 0, 0, "It feels like there's something\0different... wonder what happened\0in \"The World?\"\0" },
};

ccEvMsgData pcMsg13_27[1] = {
    { 0, 0, "It feels like there's something\0different... wonder what happened\0in \"The World?\"\0" },
};

ccEvMsgData* pcMsg13[48] = {
    pcMsg13_00,
    pcMsg13_10,
    pcMsg13_20,
    pcMsg13_01,
    pcMsg13_11,
    pcMsg13_21,
    pcMsg13_02,
    pcMsg13_12,
    pcMsg13_22,
    pcMsg13_03,
    pcMsg13_13,
    pcMsg13_23,
    pcMsg13_04,
    pcMsg13_14,
    pcMsg13_24,
    pcMsg13_05,
    pcMsg13_15,
    pcMsg13_25,
    pcMsg13_06,
    pcMsg13_16,
    pcMsg13_26,
    pcMsg13_07,
    pcMsg13_17,
    pcMsg13_27,
    pcMsg13_01,
    pcMsg13_01,
    pcMsg13_01,
    pcMsg13_01,
    pcMsg13_01,
    pcMsg13_01,
    pcMsg13_01,
    pcMsg13_01,
    pcMsg13_01,
    pcMsg13_01,
    pcMsg13_01,
    pcMsg13_01,
    pcMsg13_01,
    pcMsg13_01,
    pcMsg13_01,
    pcMsg13_01,
    pcMsg13_01,
    pcMsg13_01,
    pcMsg13_01,
    pcMsg13_01,
    pcMsg13_01,
    pcMsg13_01,
    pcMsg13_01,
    pcMsg13_01,
};

ccEvMsgData pcMsg14_00[1] = {
    { 0x100, 0, "Cats are so cute!\0\0\0" },
};

ccEvMsgData pcMsg14_10[1] = {
    { 0, 0, "Meow! Oh wait, my cats are calling\0me. I gotta go.\0\0" },
};

ccEvMsgData pcMsg14_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg14_01[1] = {
    { 0, 0, "I just love their paws...\0\0\0" },
};

ccEvMsgData pcMsg14_11[2] = {
    { 0x1, 0, "He-ow! That's my new greeting.\0\0\0" },
    { 0, 0, "What do you think? It's half human\0and half cat. Pretty cool, huh?\0\0" },
};

ccEvMsgData pcMsg14_21[1] = {
    { 0, 0, "Let me introduce my cats.\0Maine, a Maine Coon and Blue,\0a Blue Russian. Creative names, eh?\0" },
};

ccEvMsgData pcMsg14_02[1] = {
    { 0, 0, "Cats sitting out in the sun\0always look so content.\0\0" },
};

ccEvMsgData pcMsg14_12[2] = {
    { 0x1, 0, "All the cat lovers out there\0will probably use it.\0It'll spread like wildfire.\0" },
    { 0, 0, "Do you think it'll be popular?\0\0\0" },
};

ccEvMsgData pcMsg14_22[1] = {
    { 0, 0, "Cats sound like babies when they\0cry at night. Kinda creepy!\0But also cute at the same time...\0" },
};

ccEvMsgData pcMsg14_03[1] = {
    { 0, 0, "My cat stays up with me when I\0drink. I know it's for food, but\0it's kinda nice.\0" },
};

ccEvMsgData pcMsg14_13[1] = {
    { 0, 0, "I bought the best cat toys!\0Made from 100%% cat hair.\0I just love cats.\0" },
};

ccEvMsgData pcMsg14_23[1] = {
    { 0, 0, "I wanna be more cat-like and cute.\0Can guys wear those cat ears?\0Have you seen any guys wearing 'em?\0" },
};

ccEvMsgData pcMsg14_04[1] = {
    { 0, 0, "My cat always bites me...\0=)\0\0" },
};

ccEvMsgData pcMsg14_14[1] = {
    { 0, 0, "My cat always bites me...\0=)\0\0" },
};

ccEvMsgData pcMsg14_24[1] = {
    { 0, 0, "My cat always bites me...\0=)\0\0" },
};

ccEvMsgData pcMsg14_05[1] = {
    { 0, 0, "You're not supposed to feed\0onions or leeks to cats.\0\0" },
};

ccEvMsgData pcMsg14_15[1] = {
    { 0, 0, "You're not supposed to feed\0onions or leeks to cats.\0\0" },
};

ccEvMsgData pcMsg14_25[1] = {
    { 0, 0, "You're not supposed to feed\0onions or leeks to cats.\0\0" },
};

ccEvMsgData pcMsg14_07[1] = {
    { 0, 0, "I think I can understand what\0cats are saying these days...\0\0" },
};

ccEvMsgData pcMsg14_17[1] = {
    { 0, 0, "I think I can understand what\0cats are saying these days...\0\0" },
};

ccEvMsgData pcMsg14_27[1] = {
    { 0, 0, "I think I can understand what\0cats are saying these days...\0\0" },
};

ccEvMsgData* pcMsg14[48] = {
    pcMsg14_00,
    pcMsg14_10,
    pcMsg14_20,
    pcMsg14_01,
    pcMsg14_11,
    pcMsg14_21,
    pcMsg14_02,
    pcMsg14_12,
    pcMsg14_22,
    pcMsg14_03,
    pcMsg14_13,
    pcMsg14_23,
    pcMsg14_04,
    pcMsg14_14,
    pcMsg14_24,
    pcMsg14_05,
    pcMsg14_15,
    pcMsg14_25,
    pcMsg14_05,
    pcMsg14_15,
    pcMsg14_25,
    pcMsg14_07,
    pcMsg14_17,
    pcMsg14_27,
    pcMsg14_01,
    pcMsg14_01,
    pcMsg14_01,
    pcMsg14_01,
    pcMsg14_01,
    pcMsg14_01,
    pcMsg14_01,
    pcMsg14_01,
    pcMsg14_01,
    pcMsg14_01,
    pcMsg14_01,
    pcMsg14_01,
    pcMsg14_01,
    pcMsg14_01,
    pcMsg14_01,
    pcMsg14_01,
    pcMsg14_01,
    pcMsg14_01,
    pcMsg14_01,
    pcMsg14_01,
    pcMsg14_01,
    pcMsg14_01,
    pcMsg14_01,
    pcMsg14_01,
};

ccEvMsgData pcMsg15_00[1] = {
    { 0x100, 0, "Hiya!\0You wanna trade?\0\0" },
};

ccEvMsgData pcMsg15_10[2] = {
    { 0x1, 0, "...What? Nothing?! I thought I\0wrote the whole script! It\0must've been a dream!\0" },
    { 0, 0, "This is definitely not good. I'd\0better get started right away.\0Catch you later.\0" },
};

ccEvMsgData pcMsg15_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg15_01[2] = {
    { 0x1, 0, "Back when I worked in the office,\0dinner was a pain, but now that\0I work at home...\0" },
    { 0, 0, "...lunch is also a pain...\0\0\0" },
};

ccEvMsgData pcMsg15_11[2] = {
    { 0x1, 0, "I really shouldn't be doing this.\0I have a deadline to meet.\0\0" },
    { 0, 0, "But I just can't help it...\0This is so addicting...\0\0" },
};

ccEvMsgData pcMsg15_21[2] = {
    { 0x1, 0, "Hey, what're you having for dinner?\0Let's see, I had fried rice\0yesterday and curry today...\0" },
    { 0, 0, "Hey, wait a sec! How about curry\0fried rice?! Call me Chef Gyokuro\0from now on.\0" },
};

ccEvMsgData pcMsg15_02[2] = {
    { 0x1, 0, "I work at home, but they started\0construction so I can't get\0anything done during the day...\0" },
    { 0, 0, "So, I decided to work at night.\0When am I supposed to sleep?\0\0" },
};

ccEvMsgData pcMsg15_12[2] = {
    { 0x1, 0, "I heard people are dishing out real\0money for rare items. CC bans that\0kind of action... but oh well...\0" },
    { 0, 0, "I don't want it that bad... I can\0barely make my rent as is... I hope\0I can pay my bills this month...\0" },
};

ccEvMsgData pcMsg15_22[2] = {
    { 0x1, 0, "If I only had a girlfriend\0I wouldn't have to worry about\0eating out alone...\0" },
    { 0, 0, "Then we could feed each other\0as well... It's so lonely eating\0by myself...\0" },
};

ccEvMsgData pcMsg15_03[1] = {
    { 0, 0, "I got a damn cold sore.\0\0\0" },
};

ccEvMsgData pcMsg15_13[2] = {
    { 0x1, 0, "Well, I'd better get back to work.\0...\0\0" },
    { 0, 0, "OK, just one more level...\0\0\0" },
};

ccEvMsgData pcMsg15_23[2] = {
    { 0x1, 0, "Oh yeah, I poured curry over some\0fried rice and it was great. It'll\0revolutionize menus from now on.\0" },
    { 0, 0, "I should've studied cooking.\0Think it's too late to become a\0chef?\0" },
};

ccEvMsgData pcMsg15_04[1] = {
    { 0, 0, "You know a good ramen place?\0\0\0" },
};

ccEvMsgData pcMsg15_14[1] = {
    { 0, 0, "You know a good ramen place?\0\0\0" },
};

ccEvMsgData pcMsg15_24[1] = {
    { 0, 0, "You know a good ramen place?\0\0\0" },
};

ccEvMsgData pcMsg15_05[1] = {
    { 0, 0, "I had this great nose-hair that\0I kept, but I lost it...\0What am I supposed to do?\0" },
};

ccEvMsgData pcMsg15_15[1] = {
    { 0, 0, "I had this great nose-hair that\0I kept, but I lost it...\0What am I supposed to do?\0" },
};

ccEvMsgData pcMsg15_25[1] = {
    { 0, 0, "I had this great nose-hair that\0I kept, but I lost it...\0What am I supposed to do?\0" },
};

ccEvMsgData pcMsg15_06[1] = {
    { 0, 0, "Don't you just hate it when\0your nose starts to itch when\0you're out?\0" },
};

ccEvMsgData pcMsg15_16[1] = {
    { 0, 0, "Don't you just hate it when\0your nose starts to itch when\0you're out?\0" },
};

ccEvMsgData pcMsg15_26[1] = {
    { 0, 0, "Don't you just hate it when\0your nose starts to itch when\0you're out?\0" },
};

ccEvMsgData pcMsg15_07[1] = {
    { 0, 0, "Heh heh heh,\0I got a girlfriend.\0I met her here.\0" },
};

ccEvMsgData pcMsg15_17[1] = {
    { 0, 0, "Heh heh heh,\0I got a girlfriend.\0I met her here.\0" },
};

ccEvMsgData pcMsg15_27[1] = {
    { 0, 0, "Heh heh heh,\0I got a girlfriend.\0I met her here.\0" },
};

ccEvMsgData* pcMsg15[48] = {
    pcMsg15_00,
    pcMsg15_10,
    pcMsg15_20,
    pcMsg15_01,
    pcMsg15_11,
    pcMsg15_21,
    pcMsg15_02,
    pcMsg15_12,
    pcMsg15_22,
    pcMsg15_03,
    pcMsg15_13,
    pcMsg15_23,
    pcMsg15_04,
    pcMsg15_14,
    pcMsg15_24,
    pcMsg15_05,
    pcMsg15_15,
    pcMsg15_25,
    pcMsg15_06,
    pcMsg15_16,
    pcMsg15_26,
    pcMsg15_07,
    pcMsg15_17,
    pcMsg15_27,
    pcMsg15_01,
    pcMsg15_01,
    pcMsg15_01,
    pcMsg15_01,
    pcMsg15_01,
    pcMsg15_01,
    pcMsg15_01,
    pcMsg15_01,
    pcMsg15_01,
    pcMsg15_01,
    pcMsg15_01,
    pcMsg15_01,
    pcMsg15_01,
    pcMsg15_01,
    pcMsg15_01,
    pcMsg15_01,
    pcMsg15_01,
    pcMsg15_01,
    pcMsg15_01,
    pcMsg15_01,
    pcMsg15_01,
    pcMsg15_01,
    pcMsg15_01,
    pcMsg15_01,
};

ccEvMsgData pcMsg16_00[1] = {
    { 0x100, 0, "Good Morning!\0...or is it good afternoon?\0\0" },
};

ccEvMsgData pcMsg16_10[1] = {
    { 0, 0, "I shouldn't be talking about\0this... it's really embarrassing.\0It's only going to get worse...\0" },
};

ccEvMsgData pcMsg16_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg16_01[2] = {
    { 0x1, 0, "During summer, I long for the\0biting chill of winter.\0\0" },
    { 0, 0, "And in winter, I miss the glaring\0hot summer sun...\0Am I selfish...?\0" },
};

ccEvMsgData pcMsg16_11[2] = {
    { 0x1, 0, "I swear I had loads of cash in here,\0but there's barely anything in\0my wallet now..\0" },
    { 0, 0, "Don't you ever dream of episodes\0like that?\0\0" },
};

ccEvMsgData pcMsg16_21[1] = {
    { 0, 0, "Sometimes I take a nap and\0end up sleeping the entire day.\0\0" },
};

ccEvMsgData pcMsg16_02[2] = {
    { 0x1, 0, "I eat ice cream next to the\0heater in the winter...\0\0" },
    { 0, 0, "And eat hot stew by the AC\0in the summer...\0Is that wrong...?\0" },
};

ccEvMsgData pcMsg16_12[1] = {
    { 0, 0, "Yeah, like when you're looking\0for something only to find it\0in you own hand.\0" },
};

ccEvMsgData pcMsg16_22[1] = {
    { 0, 0, "I went shopping yesterday, but\0I was wearing my shoes on\0the wrong feet.\0" },
};

ccEvMsgData pcMsg16_03[1] = {
    { 0, 0, "I went out to eat and couldn't\0decide what to order, and then\0forgot what I ordered...\0" },
};

ccEvMsgData pcMsg16_13[1] = {
    { 0, 0, "Sometimes, I forget to have breakfast,\0but I think I'll make it up at lunch and\0end up not eating anything at all.\0" },
};

ccEvMsgData pcMsg16_23[2] = {
    { 0x1, 0, "Listen to this; I'm such a romantic...\0I look up at the summer sky filled...\0\0" },
    { 0, 0, "...with fireworks and stop in my\0tracks to touch the snowflakes\0that whirl in the winter sky...\0" },
};

ccEvMsgData pcMsg16_04[1] = {
    { 0, 0, "You ever lost sleep trying to\0remember something and then\0slept all day?\0" },
};

ccEvMsgData pcMsg16_14[1] = {
    { 0, 0, "You ever lost sleep trying to\0remember something and then\0slept all day?\0" },
};

ccEvMsgData pcMsg16_24[1] = {
    { 0, 0, "You ever lost sleep trying to\0remember something and then\0slept all day?\0" },
};

ccEvMsgData pcMsg16_05[1] = {
    { 0, 0, "You ever thought you lost one\0of your contacts and then found\0you had both in one eye?\0" },
};

ccEvMsgData pcMsg16_15[1] = {
    { 0, 0, "You ever thought you lost one\0of your contacts and then found\0you had both in one eye?\0" },
};

ccEvMsgData pcMsg16_25[1] = {
    { 0, 0, "You ever thought you lost one\0of your contacts and then found\0you had both in one eye?\0" },
};

ccEvMsgData pcMsg16_06[1] = {
    { 0, 0, "The other day I got a nice warm\0can of orange juice from the\0vending machine...\0" },
};

ccEvMsgData pcMsg16_16[1] = {
    { 0, 0, "The other day I got a nice warm\0can of orange juice from the\0vending machine...\0" },
};

ccEvMsgData pcMsg16_26[1] = {
    { 0, 0, "The other day I got a nice warm\0can of orange juice from the\0vending machine...\0" },
};

ccEvMsgData pcMsg16_07[1] = {
    { 0, 0, "Don't you sometimes end up with\0curry when you're making stew?\0...or am I the only one?\0" },
};

ccEvMsgData pcMsg16_17[1] = {
    { 0, 0, "Don't you sometimes end up with\0curry when you're making stew?\0...or am I the only one?\0" },
};

ccEvMsgData pcMsg16_27[1] = {
    { 0, 0, "Don't you sometimes end up with\0curry when you're making stew?\0...or am I the only one?\0" },
};

ccEvMsgData* pcMsg16[48] = {
    pcMsg16_00,
    pcMsg16_10,
    pcMsg16_20,
    pcMsg16_01,
    pcMsg16_11,
    pcMsg16_21,
    pcMsg16_02,
    pcMsg16_12,
    pcMsg16_22,
    pcMsg16_03,
    pcMsg16_13,
    pcMsg16_23,
    pcMsg16_04,
    pcMsg16_14,
    pcMsg16_24,
    pcMsg16_05,
    pcMsg16_15,
    pcMsg16_25,
    pcMsg16_06,
    pcMsg16_16,
    pcMsg16_26,
    pcMsg16_07,
    pcMsg16_17,
    pcMsg16_27,
    pcMsg16_01,
    pcMsg16_01,
    pcMsg16_01,
    pcMsg16_01,
    pcMsg16_01,
    pcMsg16_01,
    pcMsg16_01,
    pcMsg16_01,
    pcMsg16_01,
    pcMsg16_01,
    pcMsg16_01,
    pcMsg16_01,
    pcMsg16_01,
    pcMsg16_01,
    pcMsg16_01,
    pcMsg16_01,
    pcMsg16_01,
    pcMsg16_01,
    pcMsg16_01,
    pcMsg16_01,
    pcMsg16_01,
    pcMsg16_01,
    pcMsg16_01,
    pcMsg16_01,
};

ccEvMsgData pcMsg17_00[1] = {
    { 0x100, 0, "Hello!\0Have you gotten used to the game?\0\0" },
};

ccEvMsgData pcMsg17_10[1] = {
    { 0, 0, "Um... I gotta go to the bathroom.\0I'll talk to you later.\0\0" },
};

ccEvMsgData pcMsg17_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg17_01[2] = {
    { 0x1, 0, "Random keywords are convenient,\0but if you're not careful you can\0end up in a high level area.\0" },
    { 0, 0, "It might be best to use words\0that can control levels in the\0beginning.\0" },
};

ccEvMsgData pcMsg17_11[2] = {
    { 0x1, 0, "Do you have any pets? I have a cat\0and she's adorable!!\0\0" },
    { 0, 0, "...Oh no! I forgot to feed her!!!\0Bye!!\0\0" },
};

ccEvMsgData pcMsg17_21[1] = {
    { 0, 0, "I've been pulling all nighters\0playing this game. I'm running on\0pure adrenaline now.\0" },
};

ccEvMsgData pcMsg17_02[2] = {
    { 0x1, 0, "Random keywords are convenient,\0but if you're not careful you can\0end up in a high level area.\0" },
    { 0, 0, "It might be best to use words\0that can control levels in the\0beginning.\0" },
};

ccEvMsgData pcMsg17_12[2] = {
    { 0x1, 0, "Do you have any pets? I have a\0cat.\0\0" },
    { 0, 0, "I was talking to Meowman about\0cats the other day. You think\0I'm bad?! Try talking to him!\0" },
};

ccEvMsgData pcMsg17_22[1] = {
    { 0, 0, "I'm trying to break the record. \0" "48 hours non-stop! I don't know\0how much longer I can go, though.\0" },
};

ccEvMsgData pcMsg17_03[1] = {
    { 0, 0, "I sometimes see something weird\0in the sky...\0Do you know what it is?\0" },
};

ccEvMsgData pcMsg17_13[1] = {
    { 0, 0, "The server crash was OK, but\0I had to reset everything and\0start all over... Oh well...\0" },
};

ccEvMsgData pcMsg17_23[1] = {
    { 0, 0, "It was hard for me when I\0played all night too... but\0\"The World\" is so much fun!\0" },
};

ccEvMsgData pcMsg17_04[1] = {
    { 0, 0, "If you want to use powerful\0weapons, you need to raise\0your level.\0" },
};

ccEvMsgData pcMsg17_14[1] = {
    { 0, 0, "If you want to use powerful\0weapons, you need to raise\0your level.\0" },
};

ccEvMsgData pcMsg17_24[1] = {
    { 0, 0, "If you want to use powerful\0weapons, you need to raise\0your level.\0" },
};

ccEvMsgData pcMsg17_05[1] = {
    { 0, 0, "Saving is good to avoid cats\0hitting the reset button...\0\0" },
};

ccEvMsgData pcMsg17_15[1] = {
    { 0, 0, "Saving is good to avoid cats\0hitting the reset button...\0\0" },
};

ccEvMsgData pcMsg17_25[1] = {
    { 0, 0, "Saving is good to avoid cats\0hitting the reset button...\0\0" },
};

ccEvMsgData pcMsg17_07[1] = {
    { 0, 0, "I'm only playing 1 hour a day!\0...starting tomorrow =-)\0\0" },
};

ccEvMsgData pcMsg17_17[1] = {
    { 0, 0, "I'm only playing 1 hour a day!\0...starting tomorrow =-)\0\0" },
};

ccEvMsgData pcMsg17_27[1] = {
    { 0, 0, "I'm only playing 1 hour a day!\0...starting tomorrow =-)\0\0" },
};

ccEvMsgData* pcMsg17[48] = {
    pcMsg17_00,
    pcMsg17_10,
    pcMsg17_20,
    pcMsg17_01,
    pcMsg17_11,
    pcMsg17_21,
    pcMsg17_02,
    pcMsg17_12,
    pcMsg17_22,
    pcMsg17_03,
    pcMsg17_13,
    pcMsg17_23,
    pcMsg17_04,
    pcMsg17_14,
    pcMsg17_24,
    pcMsg17_05,
    pcMsg17_15,
    pcMsg17_25,
    pcMsg17_05,
    pcMsg17_15,
    pcMsg17_25,
    pcMsg17_07,
    pcMsg17_17,
    pcMsg17_27,
    pcMsg17_01,
    pcMsg17_01,
    pcMsg17_01,
    pcMsg17_01,
    pcMsg17_01,
    pcMsg17_01,
    pcMsg17_01,
    pcMsg17_01,
    pcMsg17_01,
    pcMsg17_01,
    pcMsg17_01,
    pcMsg17_01,
    pcMsg17_01,
    pcMsg17_01,
    pcMsg17_01,
    pcMsg17_01,
    pcMsg17_01,
    pcMsg17_01,
    pcMsg17_01,
    pcMsg17_01,
    pcMsg17_01,
    pcMsg17_01,
    pcMsg17_01,
    pcMsg17_01,
};

ccEvMsgData pcMsg18_00[1] = {
    { 0x100, 0, "Hey, what's up?\0\0\0" },
};

ccEvMsgData pcMsg18_10[1] = {
    { 0, 0, "I'm having trouble writing my new\0song. I can't make it rhyme right.\0I'm going to sit on it for a while.\0" },
};

ccEvMsgData pcMsg18_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg18_01[1] = {
    { 0, 0, "It's good to stock up on scrolls\0in the beginning since you don't\0have that many skills.\0" },
};

ccEvMsgData pcMsg18_11[1] = {
    { 0, 0, "I've started rapping.\0It's a great way to unwind.\0Check, check it out.\0" },
};

ccEvMsgData pcMsg18_21[1] = {
    { 0, 0, "I lived in Russia for a year.\0I can speak a little Russian, so\0I'll teach you sometime.\0" },
};

ccEvMsgData pcMsg18_02[1] = {
    { 0, 0, "Saving often at the Recorder\0is common sense.\0Oh $hit! I have homework!\0" },
};

ccEvMsgData pcMsg18_12[2] = {
    { 0x1, 0, "But I'm a beginner so they\0won't let me scratch or\0do the turntables.\0" },
    { 0, 0, "WHAT?!\0Rappers and DJs are different?!\0\0" },
};

ccEvMsgData pcMsg18_22[2] = {
    { 0x1, 0, "Here's a Russian word for the day.\0Vodka. How's that?\0\0" },
    { 0, 0, "Doesn't get any more Russian\0than that.\0\0" },
};

ccEvMsgData pcMsg18_03[2] = {
    { 0x1, 0, "I became friends with this guy\0Kikurin the other day, and it \0turns out he WAS my friend!\0" },
    { 0, 0, "Isn't that funny?\0\0\0" },
};

ccEvMsgData pcMsg18_13[1] = {
    { 0, 0, "I was just rappin' since da\0server was down.\0Da name's Borscht, drop me a line.\0" },
};

ccEvMsgData pcMsg18_23[2] = {
    { 0x1, 0, "Here's a Russian word for the day.\0Gorbachev.\0How's that?\0" },
    { 0, 0, "Sounds totally Russian.\0\0\0" },
};

ccEvMsgData pcMsg18_04[1] = {
    { 0, 0, "My favorite band is going to\0break up...\0Leave me alone...\0" },
};

ccEvMsgData pcMsg18_14[1] = {
    { 0, 0, "My favorite band is going to\0break up...\0Leave me alone...\0" },
};

ccEvMsgData pcMsg18_24[1] = {
    { 0, 0, "My favorite band is going to\0break up...\0Leave me alone...\0" },
};

ccEvMsgData pcMsg18_06[1] = {
    { 0, 0, "My friend is moving...\0We just got to know each other...\0\0" },
};

ccEvMsgData pcMsg18_16[1] = {
    { 0, 0, "My friend is moving...\0We just got to know each other...\0\0" },
};

ccEvMsgData pcMsg18_26[1] = {
    { 0, 0, "My friend is moving...\0We just got to know each other...\0\0" },
};

ccEvMsgData pcMsg18_07[1] = {
    { 0, 0, "The net is just great!\0I can meet my friend here no\0matter how far away they live!\0" },
};

ccEvMsgData pcMsg18_17[1] = {
    { 0, 0, "The net is just great!\0I can meet my friend here no\0matter how far away they live!\0" },
};

ccEvMsgData pcMsg18_27[1] = {
    { 0, 0, "The net is just great!\0I can meet my friend here no\0matter how far away they live!\0" },
};

ccEvMsgData* pcMsg18[48] = {
    pcMsg18_00,
    pcMsg18_10,
    pcMsg18_20,
    pcMsg18_01,
    pcMsg18_11,
    pcMsg18_21,
    pcMsg18_02,
    pcMsg18_12,
    pcMsg18_22,
    pcMsg18_03,
    pcMsg18_13,
    pcMsg18_23,
    pcMsg18_04,
    pcMsg18_14,
    pcMsg18_24,
    pcMsg18_04,
    pcMsg18_14,
    pcMsg18_24,
    pcMsg18_06,
    pcMsg18_16,
    pcMsg18_26,
    pcMsg18_07,
    pcMsg18_17,
    pcMsg18_27,
    pcMsg18_01,
    pcMsg18_01,
    pcMsg18_01,
    pcMsg18_01,
    pcMsg18_01,
    pcMsg18_01,
    pcMsg18_01,
    pcMsg18_01,
    pcMsg18_01,
    pcMsg18_01,
    pcMsg18_01,
    pcMsg18_01,
    pcMsg18_01,
    pcMsg18_01,
    pcMsg18_01,
    pcMsg18_01,
    pcMsg18_01,
    pcMsg18_01,
    pcMsg18_01,
    pcMsg18_01,
    pcMsg18_01,
    pcMsg18_01,
    pcMsg18_01,
    pcMsg18_01,
};

ccEvMsgData pcMsg19_00[1] = {
    { 0x100, 0, "Heh heh heh.\0\0\0" },
};

ccEvMsgData pcMsg19_10[2] = {
    { 0x1, 0, "Heh heh. Now how should I take\0advantage of them next time?\0\0" },
    { 0, 0, "Hey! Don't eavesdrop! I'm still\0working on it.\0\0" },
};

ccEvMsgData pcMsg19_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg19_01[1] = {
    { 0, 0, "I heard that if you wander\0around here it raises your\0defense, heh heh heh.\0" },
};

ccEvMsgData pcMsg19_11[1] = {
    { 0, 0, "The Mac Anu bridge is pretty old\0so there's a chance you might\0fall through. Careful when you cross...\0" },
};

ccEvMsgData pcMsg19_21[2] = {
    { 0x1, 0, "Hey, isn't that Balmung?!\0\0\0" },
    { 0, 0, "You looked!\0Haha, what a nerd.\0\0" },
};

ccEvMsgData pcMsg19_02[1] = {
    { 0, 0, "I heard that if you wander\0around here, it raises your\0attack power, heh heh heh.\0" },
};

ccEvMsgData pcMsg19_12[2] = {
    { 0x1, 0, "There's so many guys who lie\0to you. Newbies get tricked a lot.\0\0" },
    { 0, 0, "Hey, you should be careful too,\0you know.\0\0" },
};

ccEvMsgData pcMsg19_22[1] = {
    { 0, 0, "Hey, I saw 10,000GPs on the\0ground in back of an alley.\0Really, check it out!\0" },
};

ccEvMsgData pcMsg19_03[1] = {
    { 0, 0, "I heard that if you wander\0around here, it raises your\0max HP, heh heh heh.\0" },
};

ccEvMsgData pcMsg19_13[1] = {
    { 0, 0, "Hey, did you know that if your\0party dies on the field, you have to\0take home the dirt on the field?\0" },
};

ccEvMsgData pcMsg19_23[1] = {
    { 0, 0, "Hey, this is what I heard, but\0\"The World\" is gonna shut down\0later this month.\0" },
};

ccEvMsgData pcMsg19_04[1] = {
    { 0, 0, "I heard that if you wander\0around here, you'll find a\0secret door, heh heh heh.\0" },
};

ccEvMsgData pcMsg19_14[1] = {
    { 0, 0, "I heard that if you wander\0around here, you'll find a\0secret door, heh heh heh.\0" },
};

ccEvMsgData pcMsg19_24[1] = {
    { 0, 0, "I heard that if you wander\0around here, you'll find a\0secret door, heh heh heh.\0" },
};

ccEvMsgData pcMsg19_05[1] = {
    { 0, 0, "I heard that if you wander\0around here, you'll get more\0money, heh heh heh.\0" },
};

ccEvMsgData pcMsg19_15[1] = {
    { 0, 0, "I heard that if you wander\0around here, you'll get more\0money, heh heh heh.\0" },
};

ccEvMsgData pcMsg19_25[1] = {
    { 0, 0, "I heard that if you wander\0around here, you'll get more\0money, heh heh heh.\0" },
};

ccEvMsgData pcMsg19_06[1] = {
    { 0, 0, "I heard that if you wander\0around here, you're wasting\0your time, heh heh heh.\0" },
};

ccEvMsgData pcMsg19_16[1] = {
    { 0, 0, "I heard that if you wander\0around here, you're wasting\0your time, heh heh heh.\0" },
};

ccEvMsgData pcMsg19_26[1] = {
    { 0, 0, "I heard that if you wander\0around here, you're wasting\0your time, heh heh heh.\0" },
};

ccEvMsgData pcMsg19_07[1] = {
    { 0, 0, "I heard that if you wander\0around here, it raises your\0defense, heh heh heh.\0" },
};

ccEvMsgData pcMsg19_17[1] = {
    { 0, 0, "I heard that if you wander\0around here, it raises your\0defense, heh heh heh.\0" },
};

ccEvMsgData pcMsg19_27[1] = {
    { 0, 0, "I heard that if you wander\0around here, it raises your\0defense, heh heh heh.\0" },
};

ccEvMsgData* pcMsg19[48] = {
    pcMsg19_00,
    pcMsg19_10,
    pcMsg19_20,
    pcMsg19_01,
    pcMsg19_11,
    pcMsg19_21,
    pcMsg19_02,
    pcMsg19_12,
    pcMsg19_22,
    pcMsg19_03,
    pcMsg19_13,
    pcMsg19_23,
    pcMsg19_04,
    pcMsg19_14,
    pcMsg19_24,
    pcMsg19_05,
    pcMsg19_15,
    pcMsg19_25,
    pcMsg19_06,
    pcMsg19_16,
    pcMsg19_26,
    pcMsg19_07,
    pcMsg19_17,
    pcMsg19_27,
    pcMsg19_01,
    pcMsg19_01,
    pcMsg19_01,
    pcMsg19_01,
    pcMsg19_01,
    pcMsg19_01,
    pcMsg19_01,
    pcMsg19_01,
    pcMsg19_01,
    pcMsg19_01,
    pcMsg19_01,
    pcMsg19_01,
    pcMsg19_01,
    pcMsg19_01,
    pcMsg19_01,
    pcMsg19_01,
    pcMsg19_01,
    pcMsg19_01,
    pcMsg19_01,
    pcMsg19_01,
    pcMsg19_01,
    pcMsg19_01,
    pcMsg19_01,
    pcMsg19_01,
};

ccEvMsgData pcMsg20_00[1] = {
    { 0x100, 0, "Hey, hey, hey, how're you doing?\0\0\0" },
};

ccEvMsgData pcMsg20_10[1] = {
    { 0, 0, "Hey hey hey hey. You're buggin'\0me. Do you have to talk to me\0now?\0" },
};

ccEvMsgData pcMsg20_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg20_01[1] = {
    { 0, 0, "Hey, hey, hey, which do you like\0better, curry or ramen?\0\0" },
};

ccEvMsgData pcMsg20_11[1] = {
    { 0, 0, "Hey hey hey hey!\0Do you prefer bread or rice?\0\0" },
};

ccEvMsgData pcMsg20_21[2] = {
    { 0x1, 0, "Heyheyheyheyheyheyheyhey\0Heyheyheyheyheyheyheyhey\0Heyheyheyheyheyheyheyhey\0" },
    { 0, 0, "So, how many times did I say, \"hey\"?\0\0\0" },
};

ccEvMsgData pcMsg20_02[1] = {
    { 0, 0, "Hey, hey, hey, have you seen\0a weird object in the sky?\0\0" },
};

ccEvMsgData pcMsg20_12[1] = {
    { 0, 0, "Hey hey hey hey!\0Isn't there an annoying guy that\0keeps asking you stuff?\0" },
};

ccEvMsgData pcMsg20_22[1] = {
    { 0, 0, "Hey hey hey hey!\0Do you like me or hate me?\0\0" },
};

ccEvMsgData pcMsg20_03[1] = {
    { 0, 0, "Hey, hey, hey, I heard a strange\0sound. Do you know anything\0about it?\0" },
};

ccEvMsgData pcMsg20_13[1] = {
    { 0, 0, "Hey hey hey hey!\0Am I bothering you?\0\0" },
};

ccEvMsgData pcMsg20_23[1] = {
    { 0, 0, "Hey hey hey hey!\0Or yo yo yo yo!\0Which do you prefer?\0" },
};

ccEvMsgData pcMsg20_04[1] = {
    { 0, 0, "Hey, hey, hey, I haven't touched\0this game in ages and then got\0scolded for playing too much.\0" },
};

ccEvMsgData pcMsg20_14[1] = {
    { 0, 0, "Hey, hey, hey, I haven't touched\0this game in ages and then got\0scolded for playing too much.\0" },
};

ccEvMsgData pcMsg20_24[1] = {
    { 0, 0, "Hey, hey, hey, I haven't touched\0this game in ages and then got\0scolded for playing too much.\0" },
};

ccEvMsgData pcMsg20_05[1] = {
    { 0, 0, "Hey, hey, hey, have you ever had\0someone save over your data?\0\0" },
};

ccEvMsgData pcMsg20_15[1] = {
    { 0, 0, "Hey, hey, hey, have you ever had\0someone save over your data?\0\0" },
};

ccEvMsgData pcMsg20_25[1] = {
    { 0, 0, "Hey, hey, hey, have you ever had\0someone save over your data?\0\0" },
};

ccEvMsgData pcMsg20_06[1] = {
    { 0, 0, "Hey, hey, hey, do you know\0about the server crash?\0\0" },
};

ccEvMsgData pcMsg20_16[1] = {
    { 0, 0, "Hey, hey, hey, do you know\0about the server crash?\0\0" },
};

ccEvMsgData pcMsg20_26[1] = {
    { 0, 0, "Hey, hey, hey, do you know\0about the server crash?\0\0" },
};

ccEvMsgData pcMsg20_07[1] = {
    { 0, 0, "Hey, hey, hey, do you put\0soy sauce or hot sauce on\0fried foods?\0" },
};

ccEvMsgData pcMsg20_17[1] = {
    { 0, 0, "Hey, hey, hey, do you put\0soy sauce or hot sauce on\0fried foods?\0" },
};

ccEvMsgData pcMsg20_27[1] = {
    { 0, 0, "Hey, hey, hey, do you put\0soy sauce or hot sauce on\0fried foods?\0" },
};

ccEvMsgData* pcMsg20[48] = {
    pcMsg20_00,
    pcMsg20_10,
    pcMsg20_20,
    pcMsg20_01,
    pcMsg20_11,
    pcMsg20_21,
    pcMsg20_02,
    pcMsg20_12,
    pcMsg20_22,
    pcMsg20_03,
    pcMsg20_13,
    pcMsg20_23,
    pcMsg20_04,
    pcMsg20_14,
    pcMsg20_24,
    pcMsg20_05,
    pcMsg20_15,
    pcMsg20_25,
    pcMsg20_06,
    pcMsg20_16,
    pcMsg20_26,
    pcMsg20_07,
    pcMsg20_17,
    pcMsg20_27,
    pcMsg20_01,
    pcMsg20_01,
    pcMsg20_01,
    pcMsg20_01,
    pcMsg20_01,
    pcMsg20_01,
    pcMsg20_01,
    pcMsg20_01,
    pcMsg20_01,
    pcMsg20_01,
    pcMsg20_01,
    pcMsg20_01,
    pcMsg20_01,
    pcMsg20_01,
    pcMsg20_01,
    pcMsg20_01,
    pcMsg20_01,
    pcMsg20_01,
    pcMsg20_01,
    pcMsg20_01,
    pcMsg20_01,
    pcMsg20_01,
    pcMsg20_01,
    pcMsg20_01,
};

ccEvMsgData pcMsg21_00[1] = {
    { 0x100, 0, "Um...\0Have we met?\0\0" },
};

ccEvMsgData pcMsg21_10[1] = {
    { 0, 0, "Um... who're you again? Your\0name's on the tip of my tongue.\0Oh well, I'll remember next time.\0" },
};

ccEvMsgData pcMsg21_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg21_01[1] = {
    { 0, 0, "Killing weak enemies doesn't\0do much to your EXP.\0\0" },
};

ccEvMsgData pcMsg21_11[2] = {
    { 0x1, 0, "Sorry!\0I'm so forgetful these days.\0I'll remember; wait a sec.\0" },
    { 0, 0, "Wait, have we met in real life?\0\0\0" },
};

ccEvMsgData pcMsg21_21[2] = {
    { 0x1, 0, "My neck starts to hurt after\0playing the game too much.\0My mom tells me to quit.\0" },
    { 0, 0, "But that just ain't gonna happen.\0\0\0" },
};

ccEvMsgData pcMsg21_02[1] = {
    { 0, 0, "You should check the Board often.\0\0\0" },
};

ccEvMsgData pcMsg21_12[2] = {
    { 0x1, 0, "Hey, you're Yoshida, right?\0I'm always like this. Don't take\0it personally, OK?\0" },
    { 0, 0, "Sorry about leaving you last time.\0...Say something.\0\0" },
};

ccEvMsgData pcMsg21_22[2] = {
    { 0x1, 0, "Wait a minute! Oh no, my back!!\0My back went out again!\0\0" },
    { 0, 0, "Man, this sucks...\0\0\0" },
};

ccEvMsgData pcMsg21_03[1] = {
    { 0, 0, "You should be friendly to players\0you want to form a party with.\0\0" },
};

ccEvMsgData pcMsg21_13[2] = {
    { 0, 0, "Hmmm... it may not be good\0to have too many friends...\0I can't remember who's who....\0" },
    { 0, 0, "Oh sorry. Just seems like you\0don't have many friends, you know?\0\0" },
};

ccEvMsgData pcMsg21_23[2] = {
    { 0x1, 0, "My back is just killing me these\0days. I hope I'm not sick or\0anything...\0" },
    { 0, 0, "I'd better be careful and take it\0easy...\0\0" },
};

ccEvMsgData pcMsg21_04[1] = {
    { 0, 0, "I heard they're going to open\0the servers besides \x83\xA9.\0\0" },
};

ccEvMsgData pcMsg21_14[1] = {
    { 0, 0, "I heard they're going to open\0the servers besides \x83\xA9.\0\0" },
};

ccEvMsgData pcMsg21_24[1] = {
    { 0, 0, "I heard they're going to open\0the servers besides \x83\xA9.\0\0" },
};

ccEvMsgData pcMsg21_06[1] = {
    { 0, 0, "I heard this game...\0...is dangerous...\0\0" },
};

ccEvMsgData pcMsg21_16[1] = {
    { 0, 0, "I heard this game...\0...is dangerous...\0\0" },
};

ccEvMsgData pcMsg21_26[1] = {
    { 0, 0, "I heard this game...\0...is dangerous...\0\0" },
};

ccEvMsgData pcMsg21_07[1] = {
    { 0, 0, "I heard the game continues on\0even after you finish it.\0\0" },
};

ccEvMsgData pcMsg21_17[1] = {
    { 0, 0, "I heard the game continues on\0even after you finish it.\0\0" },
};

ccEvMsgData pcMsg21_27[1] = {
    { 0, 0, "I heard the game continues on\0even after you finish it.\0\0" },
};

ccEvMsgData* pcMsg21[48] = {
    pcMsg21_00,
    pcMsg21_10,
    pcMsg21_20,
    pcMsg21_01,
    pcMsg21_11,
    pcMsg21_21,
    pcMsg21_02,
    pcMsg21_12,
    pcMsg21_22,
    pcMsg21_03,
    pcMsg21_13,
    pcMsg21_23,
    pcMsg21_04,
    pcMsg21_14,
    pcMsg21_24,
    pcMsg21_04,
    pcMsg21_14,
    pcMsg21_24,
    pcMsg21_06,
    pcMsg21_16,
    pcMsg21_26,
    pcMsg21_07,
    pcMsg21_17,
    pcMsg21_27,
    pcMsg21_01,
    pcMsg21_01,
    pcMsg21_01,
    pcMsg21_01,
    pcMsg21_01,
    pcMsg21_01,
    pcMsg21_01,
    pcMsg21_01,
    pcMsg21_01,
    pcMsg21_01,
    pcMsg21_01,
    pcMsg21_01,
    pcMsg21_01,
    pcMsg21_01,
    pcMsg21_01,
    pcMsg21_01,
    pcMsg21_01,
    pcMsg21_01,
    pcMsg21_01,
    pcMsg21_01,
    pcMsg21_01,
    pcMsg21_01,
    pcMsg21_01,
    pcMsg21_01,
};

ccEvMsgData pcMsg22_00[1] = {
    { 0x100, 0, "Yo, wanna know something?\0\0\0" },
};

ccEvMsgData pcMsg22_10[1] = {
    { 0, 0, "So, do you like the Hirami\0Insider? I'll have more the next\0time we meet up. How's that?\0" },
};

ccEvMsgData pcMsg22_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg22_01[1] = {
    { 0, 0, "The number of items you can\0carry is limited, so you should\0store them at the Elf's Haven.\0" },
};

ccEvMsgData pcMsg22_11[1] = {
    { 0, 0, "If you wanna save money,\0you gotta sell off your items.\0\0" },
};

ccEvMsgData pcMsg22_21[1] = {
    { 0, 0, "Hirami says be careful of\0weird players on the field...\0Be aware of your surroundings.\0" },
};

ccEvMsgData pcMsg22_02[2] = {
    { 0x1, 0, "If you change your equipment,\0your skills change as well.\0\0" },
    { 0, 0, "You should pay attention to\0skills and not parameters, when\0choosing new equipment.\0" },
};

ccEvMsgData pcMsg22_12[1] = {
    { 0, 0, "I heard there's a rare item\0called, \"Hyakkidouran.\" What\0language is that? It's so cool.\0" },
};

ccEvMsgData pcMsg22_22[2] = {
    { 0x1, 0, "Hirami thinks the PC named Wing\0is very weird. Hirami's advice?\0Stay away! FAR away.\0" },
    { 0, 0, "I was also talking to Cima...\0This one was in a trance.\0Talk about 2 weirdos...!\0" },
};

ccEvMsgData pcMsg22_03[1] = {
    { 0, 0, "I heard there's magic to summon\0a giant goblin.\0\0" },
};

ccEvMsgData pcMsg22_13[2] = {
    { 0x1, 0, "The Japanese version of \"The World\"\0is still Version 2.01.\0\0" },
    { 0, 0, "I guess patches for different\0countries take a while.\0\0" },
};

ccEvMsgData pcMsg22_23[2] = {
    { 0x1, 0, "According to Hirami's\0investigation, poison waves\0were extracted from Henako!\0" },
    { 0, 0, "Go figure.\0\0\0" },
};

ccEvMsgData pcMsg22_04[1] = {
    { 0, 0, "There are items called \"Books\"\0that can permanently raise your\0status.\0" },
};

ccEvMsgData pcMsg22_14[1] = {
    { 0, 0, "There are items called \"Books\"\0that can permanently raise your\0status.\0" },
};

ccEvMsgData pcMsg22_24[1] = {
    { 0, 0, "There are items called \"Books\"\0that can permanently raise your\0status.\0" },
};

// Unused; retail's link dropped them
ccEvMsgData pcMsg22_05[1];
ccEvMsgData pcMsg22_15[1];
ccEvMsgData pcMsg22_25[1];

ccEvMsgData pcMsg22_06[1] = {
    { 0, 0, "I heard there's an item called\0Lady Killers.\0\0" },
};

ccEvMsgData pcMsg22_16[1] = {
    { 0, 0, "I heard there's an item called\0Lady Killers.\0\0" },
};

ccEvMsgData pcMsg22_26[1] = {
    { 0, 0, "I heard there's an item called\0Lady Killers.\0\0" },
};

ccEvMsgData pcMsg22_07[1] = {
    { 0, 0, "The game creators are really\0grateful that you've played\0this far.\0" },
};

ccEvMsgData pcMsg22_17[1] = {
    { 0, 0, "The game creators are really\0grateful that you've played\0this far.\0" },
};

ccEvMsgData pcMsg22_27[1] = {
    { 0, 0, "The game creators are really\0grateful that you've played\0this far.\0" },
};

ccEvMsgData* pcMsg22[48] = {
    pcMsg22_00,
    pcMsg22_10,
    pcMsg22_20,
    pcMsg22_01,
    pcMsg22_11,
    pcMsg22_21,
    pcMsg22_02,
    pcMsg22_12,
    pcMsg22_22,
    pcMsg22_03,
    pcMsg22_13,
    pcMsg22_23,
    pcMsg22_04,
    pcMsg22_14,
    pcMsg22_24,
    pcMsg22_04,
    pcMsg22_14,
    pcMsg22_24,
    pcMsg22_06,
    pcMsg22_16,
    pcMsg22_26,
    pcMsg22_07,
    pcMsg22_17,
    pcMsg22_27,
    pcMsg22_01,
    pcMsg22_01,
    pcMsg22_01,
    pcMsg22_01,
    pcMsg22_01,
    pcMsg22_01,
    pcMsg22_01,
    pcMsg22_01,
    pcMsg22_01,
    pcMsg22_01,
    pcMsg22_01,
    pcMsg22_01,
    pcMsg22_01,
    pcMsg22_01,
    pcMsg22_01,
    pcMsg22_01,
    pcMsg22_01,
    pcMsg22_01,
    pcMsg22_01,
    pcMsg22_01,
    pcMsg22_01,
    pcMsg22_01,
    pcMsg22_01,
    pcMsg22_01,
};

ccEvMsgData pcMsg23_00[1] = {
    { 0x100, 0, "Oh yeah! Come on! Right on!\0\0\0" },
};

ccEvMsgData pcMsg23_10[1] = {
    { 0, 0, "Henako is tired... Henako has no\0more energy. Time for Henako to\0sleep. Good night, says Henako.\0" },
};

ccEvMsgData pcMsg23_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg23_01[1] = {
    { 0, 0, "You're a fine gentleman.\0You got your hormones on?\0You're making me hot!\0" },
};

ccEvMsgData pcMsg23_11[1] = {
    { 0, 0, "I am Henako, the goddess of love!\0\0\0" },
};

ccEvMsgData pcMsg23_21[1] = {
    { 0, 0, "Lalalalalala\0Lalalalalala\0Lalalalalala\0" },
};

ccEvMsgData pcMsg23_02[1] = {
    { 0, 0, "I'm like, getting this strong\0aura from you. \0\0" },
};

ccEvMsgData pcMsg23_12[2] = {
    { 0x1, 0, "Let me place the Henako love beam\0upon those that are walking up\0that path.\0" },
    { 0, 0, "See? Feel the love now?\0\0\0" },
};

ccEvMsgData pcMsg23_22[1] = {
    { 0, 0, "You! Identify yourself in\0" "16 characters or less.\0\0" },
};

ccEvMsgData pcMsg23_03[1] = {
    { 0, 0, "Like, I pay attention to those\0strange vibes, but you.\0You got something else.\0" },
};

ccEvMsgData pcMsg23_13[2] = {
    { 0x1, 0, "Touch me and you'll be singed.\0I'm hot, hot, hot!\0I AM Henako Bomb 2002!\0" },
    { 0, 0, "Heeey!!\0Are you OK?\0Who would do such a thing?\0" },
};

ccEvMsgData pcMsg23_23[2] = {
    { 0x1, 0, "I'm so happy now!!\0Please meet Henako dad!\0\"So you're the boyfriend\".\0" },
    { 0, 0, "Daddy, is it OK if we get\0married tonight? \"OK.\"\0Cooool!!!! Thanks, dad!\0" },
};

ccEvMsgData pcMsg23_04[1] = {
    { 0, 0, "Hey, you know what \x83\xA9 means?\0I think it has something to do\0with the cosmos!!\0" },
};

ccEvMsgData pcMsg23_14[1] = {
    { 0, 0, "Hey, you know what \x83\xA9 means?\0I think it has something to do\0with the cosmos!!\0" },
};

ccEvMsgData pcMsg23_24[1] = {
    { 0, 0, "Hey, you know what \x83\xA9 means?\0I think it has something to do\0with the cosmos!!\0" },
};

// Unused; retail's link dropped them
ccEvMsgData pcMsg23_05[1];
ccEvMsgData pcMsg23_15[1];
ccEvMsgData pcMsg23_25[1];

ccEvMsgData pcMsg23_06[1] = {
    { 0, 0, "Hackers and rockers. Oh, they're \0both live and go for the drive!\0\0" },
};

ccEvMsgData pcMsg23_16[1] = {
    { 0, 0, "Hackers and rockers. Oh, they're \0both live and go for the drive!\0\0" },
};

ccEvMsgData pcMsg23_26[1] = {
    { 0, 0, "Hackers and rockers. Oh, they're \0both live and go for the drive!\0\0" },
};

ccEvMsgData pcMsg23_07[2] = {
    { 0x1, 0, "It seems the vibe went away and\0I'm a normal girl now.\x81\x99\0\0" },
    { 0, 0, "But without this vibe the aura of\0the cosmos is weakened and there's\0me that wants you! Kiss kiss!!\0" },
};

ccEvMsgData pcMsg23_17[2] = {
    { 0x1, 0, "It seems the vibe went away and\0I'm a normal girl now\x81\x99\0\0" },
    { 0, 0, "But without this vibe the aura of\0the cosmos is weakened and there's\0me that wants you! Kiss kiss!!\0" },
};

ccEvMsgData pcMsg23_27[2] = {
    { 0x1, 0, "It seems the vibe went away and\0I'm a normal girl now\x81\x99\0\0" },
    { 0, 0, "But without this vibe the aura of\0the cosmos is weakened and there's\0me that wants you! Kiss kiss!!\0" },
};

ccEvMsgData* pcMsg23[48] = {
    pcMsg23_00,
    pcMsg23_10,
    pcMsg23_20,
    pcMsg23_01,
    pcMsg23_11,
    pcMsg23_21,
    pcMsg23_02,
    pcMsg23_12,
    pcMsg23_22,
    pcMsg23_03,
    pcMsg23_13,
    pcMsg23_23,
    pcMsg23_04,
    pcMsg23_14,
    pcMsg23_24,
    pcMsg23_04,
    pcMsg23_14,
    pcMsg23_24,
    pcMsg23_06,
    pcMsg23_16,
    pcMsg23_26,
    pcMsg23_07,
    pcMsg23_17,
    pcMsg23_27,
    pcMsg23_01,
    pcMsg23_01,
    pcMsg23_01,
    pcMsg23_01,
    pcMsg23_01,
    pcMsg23_01,
    pcMsg23_01,
    pcMsg23_01,
    pcMsg23_01,
    pcMsg23_01,
    pcMsg23_01,
    pcMsg23_01,
    pcMsg23_01,
    pcMsg23_01,
    pcMsg23_01,
    pcMsg23_01,
    pcMsg23_01,
    pcMsg23_01,
    pcMsg23_01,
    pcMsg23_01,
    pcMsg23_01,
    pcMsg23_01,
    pcMsg23_01,
    pcMsg23_01,
};

ccEvMsgData pcMsg24_00[1] = {
    { 0x100, 0, "..........\0...Sorry....\0I was thinking about something...\0" },
};

ccEvMsgData pcMsg24_10[1] = {
    { 0, 0, "Hmm... you know what? Can you\0leave me alone for awhile? I can't\0concentrate with people around.\0" },
};

ccEvMsgData pcMsg24_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg24_01[1] = {
    { 0, 0, "How long have you been\0playing this game?\0\0" },
};

ccEvMsgData pcMsg24_11[1] = {
    { 0, 0, "What...?\0What do you want?\0\0" },
};

ccEvMsgData pcMsg24_21[2] = {
    { 0x1, 0, "Uh... wait a sec...\0Um... uh... man, I forgot what\0I was going to say!\0" },
    { 0, 0, "Wait, don't talk to me now.\0I'll remember what I wanted to\0say. Just give me a sec.\0" },
};

ccEvMsgData pcMsg24_02[1] = {
    { 0, 0, "I heard a really bad rumor\0about the game once...\0I hope it's just a rumor...\0" },
};

ccEvMsgData pcMsg24_12[1] = {
    { 0, 0, "You wanna know how to get items?\0It's not that hard.\0Use your head.\0" },
};

ccEvMsgData pcMsg24_22[2] = {
    { 0x1, 0, "Uh...wait a sec...\0Um... uh... man, I forgot what\0I was going to say!\0" },
    { 0, 0, "Oh yeah, now I remember! It's\0about the item. Uh... I think...\0\0" },
};

ccEvMsgData pcMsg24_03[1] = {
    { 0, 0, "That noise...\0It's...\0\0" },
};

ccEvMsgData pcMsg24_13[1] = {
    { 0, 0, "OK, I got it now.\0Geez, this game is really unstable.\0\0" },
};

ccEvMsgData pcMsg24_23[2] = {
    { 0x1, 0, "Oh, OK!\0I get it...\0\0" },
    { 0, 0, "But wait...\0No, can't be it...\0\0" },
};

ccEvMsgData pcMsg24_04[1] = {
    { 0, 0, "The server shutdown reopened...\0Hope it's only me...\0\0" },
};

ccEvMsgData pcMsg24_14[1] = {
    { 0, 0, "The server shutdown reopened...\0Hope it's only me...\0\0" },
};

ccEvMsgData pcMsg24_24[1] = {
    { 0, 0, "The server shutdown reopened...\0Hope it's only me...\0\0" },
};

ccEvMsgData pcMsg24_05[1] = {
    { 0, 0, "The net is filled with rumors...\0But it still bothers me...\0\0" },
};

ccEvMsgData pcMsg24_15[1] = {
    { 0, 0, "The net is filled with rumors...\0But it still bothers me...\0\0" },
};

ccEvMsgData pcMsg24_25[1] = {
    { 0, 0, "The net is filled with rumors...\0But it still bothers me...\0\0" },
};

ccEvMsgData pcMsg24_06[1] = {
    { 0, 0, "CC's announcement... it makes\0sense... but... it seems just too\0convenient...\0" },
};

ccEvMsgData pcMsg24_16[1] = {
    { 0, 0, "CC's announcement... it makes\0sense... but... it seems just too\0convenient...\0" },
};

ccEvMsgData pcMsg24_26[1] = {
    { 0, 0, "CC's announcement... it makes\0sense... but... it seems just too\0convenient...\0" },
};

ccEvMsgData pcMsg24_07[1] = {
    { 0, 0, "I'm thinking of writing a\0nonfiction novel about what\0happened in \"The World.\"\0" },
};

ccEvMsgData pcMsg24_17[1] = {
    { 0, 0, "I'm thinking of writing a\0nonfiction novel about what\0happened in \"The World.\"\0" },
};

ccEvMsgData pcMsg24_27[1] = {
    { 0, 0, "I'm thinking of writing a\0nonfiction novel about what\0happened in \"The World.\"\0" },
};

ccEvMsgData* pcMsg24[48] = {
    pcMsg24_00,
    pcMsg24_10,
    pcMsg24_20,
    pcMsg24_01,
    pcMsg24_11,
    pcMsg24_21,
    pcMsg24_02,
    pcMsg24_12,
    pcMsg24_22,
    pcMsg24_03,
    pcMsg24_13,
    pcMsg24_23,
    pcMsg24_04,
    pcMsg24_14,
    pcMsg24_24,
    pcMsg24_05,
    pcMsg24_15,
    pcMsg24_25,
    pcMsg24_06,
    pcMsg24_16,
    pcMsg24_26,
    pcMsg24_07,
    pcMsg24_17,
    pcMsg24_27,
    pcMsg24_01,
    pcMsg24_01,
    pcMsg24_01,
    pcMsg24_01,
    pcMsg24_01,
    pcMsg24_01,
    pcMsg24_01,
    pcMsg24_01,
    pcMsg24_01,
    pcMsg24_01,
    pcMsg24_01,
    pcMsg24_01,
    pcMsg24_01,
    pcMsg24_01,
    pcMsg24_01,
    pcMsg24_01,
    pcMsg24_01,
    pcMsg24_01,
    pcMsg24_01,
    pcMsg24_01,
    pcMsg24_01,
    pcMsg24_01,
    pcMsg24_01,
    pcMsg24_01,
};

ccEvMsgData pcMsg25_00[1] = {
    { 0x100, 0, "Oh, hello there.\0\0\0" },
};

ccEvMsgData pcMsg25_10[2] = {
    { 0x1, 0, "Hey hey, could you not look at me\0with those puppy dog eyes?\0\0" },
    { 0, 0, "For what it's worth, I think\0geniuses are a little whacked...\0Haha.\0" },
};

ccEvMsgData pcMsg25_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg25_01[1] = {
    { 0, 0, "I've played this game for a long\0time, but it's like the other RPGs.\0Is there a true RPG?\0" },
};

ccEvMsgData pcMsg25_11[2] = {
    { 0x1, 0, "Everyone likes stability.\0RPGs, society, everything is\0always the same.\0" },
    { 0, 0, "That's how the people like it.\0\0\0" },
};

ccEvMsgData pcMsg25_21[1] = {
    { 0, 0, "It's too peaceful. So are we just\0going to live like this? Or are we\0going to live by our own rules?\0" },
};

ccEvMsgData pcMsg25_02[1] = {
    { 0, 0, "If nothing else happens in the\0game, I don't think I'll log in\0for a while. It's too bad...\0" },
};

ccEvMsgData pcMsg25_12[1] = {
    { 0, 0, "You don't need a revolution, but\0if you're afraid of change, then how\0are we to evolve and move forward?\0" },
};

ccEvMsgData pcMsg25_22[1] = {
    { 0, 0, "What do you believe in?\0I say, go with your instinct.\0\0" },
};

ccEvMsgData pcMsg25_03[1] = {
    { 0, 0, "I didn't know there was a hidden\0event like that! I guess it's a\0deeper game than I thought.\0" },
};

ccEvMsgData pcMsg25_13[1] = {
    { 0, 0, "I think something will happen.\0Bloodshed will occur. Trust me.\0No pain, no gain.\0" },
};

ccEvMsgData pcMsg25_23[1] = {
    { 0, 0, "Don't know if it's just a one time\0deal, or if it's the beginning of\0something big... who knows?\0" },
};

ccEvMsgData pcMsg25_04[1] = {
    { 0, 0, "Didn't know they added effects\0in case the server went down. I\0must reevaluate this game.\0" },
};

ccEvMsgData pcMsg25_14[1] = {
    { 0, 0, "Didn't know they added effects\0in case the server went down. I\0must reevaluate this game.\0" },
};

ccEvMsgData pcMsg25_24[1] = {
    { 0, 0, "Didn't know they added effects\0in case the server went down. I\0must reevaluate this game.\0" },
};

ccEvMsgData pcMsg25_05[1] = {
    { 0, 0, "This is getting good.\0This is how an RPG should be!\0\0" },
};

ccEvMsgData pcMsg25_15[1] = {
    { 0, 0, "This is getting good.\0This is how an RPG should be!\0\0" },
};

ccEvMsgData pcMsg25_25[1] = {
    { 0, 0, "This is getting good.\0This is how an RPG should be!\0\0" },
};

ccEvMsgData pcMsg25_06[1] = {
    { 0, 0, "This chaos is just what I have\0been waiting for.\0I'll take the initiative!\0" },
};

ccEvMsgData pcMsg25_16[1] = {
    { 0, 0, "This chaos is just what I have\0been waiting for.\0I'll take the initiative!\0" },
};

ccEvMsgData pcMsg25_26[1] = {
    { 0, 0, "This chaos is just what I have\0been waiting for.\0I'll take the initiative!\0" },
};

ccEvMsgData pcMsg25_07[1] = {
    { 0, 0, "Dreams dashed...\0Hopes and ambition lost...\0No... I will recreate the chaos!!!\0" },
};

ccEvMsgData pcMsg25_17[1] = {
    { 0, 0, "Dreams dashed...\0Hopes and ambition lost...\0No... I will recreate the chaos!!!\0" },
};

ccEvMsgData pcMsg25_27[1] = {
    { 0, 0, "Dreams dashed...\0Hopes and ambition lost...\0No... I will recreate the chaos!!!\0" },
};

ccEvMsgData* pcMsg25[48] = {
    pcMsg25_00,
    pcMsg25_10,
    pcMsg25_20,
    pcMsg25_01,
    pcMsg25_11,
    pcMsg25_21,
    pcMsg25_02,
    pcMsg25_12,
    pcMsg25_22,
    pcMsg25_03,
    pcMsg25_13,
    pcMsg25_23,
    pcMsg25_04,
    pcMsg25_14,
    pcMsg25_24,
    pcMsg25_05,
    pcMsg25_15,
    pcMsg25_25,
    pcMsg25_06,
    pcMsg25_16,
    pcMsg25_26,
    pcMsg25_07,
    pcMsg25_17,
    pcMsg25_27,
    pcMsg25_01,
    pcMsg25_01,
    pcMsg25_01,
    pcMsg25_01,
    pcMsg25_01,
    pcMsg25_01,
    pcMsg25_01,
    pcMsg25_01,
    pcMsg25_01,
    pcMsg25_01,
    pcMsg25_01,
    pcMsg25_01,
    pcMsg25_01,
    pcMsg25_01,
    pcMsg25_01,
    pcMsg25_01,
    pcMsg25_01,
    pcMsg25_01,
    pcMsg25_01,
    pcMsg25_01,
    pcMsg25_01,
    pcMsg25_01,
    pcMsg25_01,
    pcMsg25_01,
};

ccEvMsgData pcMsg26_00[1] = {
    { 0x100, 0, "You're a long ways off before\0you can talk to me!\0\0" },
};

ccEvMsgData pcMsg26_10[2] = {
    { 0x1, 0, "Are you still here?! What's your\0problem?! Don't you get it?!\0\0" },
    { 0, 0, "If you get it, then scram.\0\0\0" },
};

ccEvMsgData pcMsg26_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg26_01[1] = {
    { 0, 0, "Nothing but losers lately. Don't\0people know this game is too\0heavy for them?\0" },
};

ccEvMsgData pcMsg26_11[1] = {
    { 0, 0, "Everyone's preoccupied with\0Balmung or Orca. \"The World\"\0doesn't revolve around THEM.\0" },
};

ccEvMsgData pcMsg26_21[1] = {
    { 0, 0, "Who do you think you're talking to!\0I'm sure you've heard of me...\0...Haven't you?!\0" },
};

ccEvMsgData pcMsg26_02[1] = {
    { 0, 0, "Hmm, am I the strongest right now?\0Haven't seen that annoying Orca\0lately...\0" },
};

ccEvMsgData pcMsg26_12[1] = {
    { 0, 0, "Hahaha!\0We're all pretty much equals.\0\0" },
};

ccEvMsgData pcMsg26_22[2] = {
    { 0x1, 0, "I've been playing since Balmung was\0a wee lad...\0\0" },
    { 0, 0, "Gotcha! Game characters\0don't \"grow up\" on screen.\0You should know that by now.\0" },
};

ccEvMsgData pcMsg26_03[1] = {
    { 0, 0, "It's getting interesting lately.\0Regular users were starting to\0bore me.\0" },
};

ccEvMsgData pcMsg26_13[1] = {
    { 0, 0, "So what's the deal?\0\0\0" },
};

ccEvMsgData pcMsg26_23[1] = {
    { 0, 0, "Wing is no good, but really cute...\0Maternal instincts kick into high gear\0around him. I wanna smother him.\0" },
};

ccEvMsgData pcMsg26_04[1] = {
    { 0, 0, "Seems like \x83\xA9 server isn't normal.\0Well it just shows how strong I\0am.\0" },
};

ccEvMsgData pcMsg26_14[1] = {
    { 0, 0, "Seems like \x83\xA9 server isn't normal.\0Well it just shows how strong I\0am.\0" },
};

ccEvMsgData pcMsg26_24[1] = {
    { 0, 0, "Seems like \x83\xA9 server isn't normal.\0Well it just shows how strong I\0am.\0" },
};

ccEvMsgData pcMsg26_05[1] = {
    { 0, 0, "You wouldn't believe the monster\0I met the other day!\0Where did it come from?!\0" },
};

ccEvMsgData pcMsg26_15[1] = {
    { 0, 0, "You wouldn't believe the monster\0I met the other day!\0Where did it come from?!\0" },
};

ccEvMsgData pcMsg26_25[1] = {
    { 0, 0, "You wouldn't believe the monster\0I met the other day!\0Where did it come from?!\0" },
};

ccEvMsgData pcMsg26_06[1] = {
    { 0, 0, "Death and destruction!\0And I will be the only one alive!\0Yes! Only me... hahahaha...\0" },
};

ccEvMsgData pcMsg26_16[1] = {
    { 0, 0, "Death and destruction!\0And I will be the only one alive!\0Yes! Only me... hahahaha...\0" },
};

ccEvMsgData pcMsg26_26[1] = {
    { 0, 0, "Death and destruction!\0And I will be the only one alive!\0Yes! Only me... hahahaha...\0" },
};

ccEvMsgData pcMsg26_07[1] = {
    { 0, 0, "It's not fun any more...\0It's back to the way it used\0to be...\0" },
};

ccEvMsgData pcMsg26_17[1] = {
    { 0, 0, "It's not fun any more...\0It's back to the way it used\0to be...\0" },
};

ccEvMsgData pcMsg26_27[1] = {
    { 0, 0, "It's not fun any more...\0It's back to the way it used\0to be...\0" },
};

ccEvMsgData* pcMsg26[48] = {
    pcMsg26_00,
    pcMsg26_10,
    pcMsg26_20,
    pcMsg26_01,
    pcMsg26_11,
    pcMsg26_21,
    pcMsg26_02,
    pcMsg26_12,
    pcMsg26_22,
    pcMsg26_03,
    pcMsg26_13,
    pcMsg26_23,
    pcMsg26_04,
    pcMsg26_14,
    pcMsg26_24,
    pcMsg26_05,
    pcMsg26_15,
    pcMsg26_25,
    pcMsg26_06,
    pcMsg26_16,
    pcMsg26_26,
    pcMsg26_07,
    pcMsg26_17,
    pcMsg26_27,
    pcMsg26_01,
    pcMsg26_01,
    pcMsg26_01,
    pcMsg26_01,
    pcMsg26_01,
    pcMsg26_01,
    pcMsg26_01,
    pcMsg26_01,
    pcMsg26_01,
    pcMsg26_01,
    pcMsg26_01,
    pcMsg26_01,
    pcMsg26_01,
    pcMsg26_01,
    pcMsg26_01,
    pcMsg26_01,
    pcMsg26_01,
    pcMsg26_01,
    pcMsg26_01,
    pcMsg26_01,
    pcMsg26_01,
    pcMsg26_01,
    pcMsg26_01,
    pcMsg26_01,
};

ccEvMsgData pcMsg27_00[1] = {
    { 0x100, 0, "I'm doing just fine, thanks.\0\0\0" },
};

ccEvMsgData pcMsg27_10[1] = {
    { 0, 0, "What? Yes, can I help you?\0\0\0" },
};

ccEvMsgData pcMsg27_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg27_01[1] = {
    { 0, 0, "I just started playing, but I\0like it already, thanks.\0\0" },
};

ccEvMsgData pcMsg27_11[1] = {
    { 0, 0, "Correct. There are some scary\0enemies.\0\0" },
};

ccEvMsgData pcMsg27_21[1] = {
    { 0, 0, "I get mistaken a lot\0for a Cossack policeman.\0\0" },
};

ccEvMsgData pcMsg27_02[1] = {
    { 0, 0, "Think I finally got a feel for\0the game, thanks.\0\0" },
};

ccEvMsgData pcMsg27_12[1] = {
    { 0, 0, "Correct. I can't seem to get good\0weapons.\0\0" },
};

ccEvMsgData pcMsg27_22[1] = {
    { 0, 0, "Correct, I have no sense of\0direction, but that's what makes\0it exciting at the same time.\0" },
};

ccEvMsgData pcMsg27_03[1] = {
    { 0, 0, "The server went down, but I\0didn't have any problems, thanks.\0\0" },
};

ccEvMsgData pcMsg27_13[2] = {
    { 0x1, 0, "The server crashing was OK, but\0lightning caused a blackout in\0our neighborhood.\0" },
    { 0, 0, "Correct. I lost 6 hours worth of\0game data...\0\0" },
};

ccEvMsgData pcMsg27_23[1] = {
    { 0, 0, "I'm logging off soon.\0Gotta get up early.\0\0" },
};

ccEvMsgData pcMsg27_04[1] = {
    { 0, 0, "There's more adventure now that \x83\xA9\0has opened, thanks.\0\0" },
};

ccEvMsgData pcMsg27_14[1] = {
    { 0, 0, "There's more adventure now that \x83\xA9\0has opened, thanks.\0\0" },
};

ccEvMsgData pcMsg27_24[1] = {
    { 0, 0, "There's more adventure now that \x83\xA9\0has opened, thanks.\0\0" },
};

ccEvMsgData pcMsg27_05[1] = {
    { 0, 0, "There are a lot of server\0problems, but I know it will\0get fixed, thanks.\0" },
};

ccEvMsgData pcMsg27_15[1] = {
    { 0, 0, "There are a lot of server\0problems, but I know it will\0get fixed, thanks.\0" },
};

ccEvMsgData pcMsg27_25[1] = {
    { 0, 0, "There's a lot of server\0problems, but I know it will\0get fixed, thanks.\0" },
};

ccEvMsgData pcMsg27_06[1] = {
    { 0, 0, "Hackers... I'm worried... thanks.\0\0\0" },
};

ccEvMsgData pcMsg27_16[1] = {
    { 0, 0, "Hackers... I'm worried... thanks.\0\0\0" },
};

ccEvMsgData pcMsg27_26[1] = {
    { 0, 0, "Hackers... I'm worried... thanks.\0\0\0" },
};

ccEvMsgData pcMsg27_07[1] = {
    { 0, 0, "It's back to normal, but I feel\0there's something different,\0thanks.\0" },
};

ccEvMsgData pcMsg27_17[1] = {
    { 0, 0, "It's back to normal, but I feel\0there's something different,\0thanks.\0" },
};

ccEvMsgData pcMsg27_27[1] = {
    { 0, 0, "It's back to normal, but I feel\0there's something different,\0thanks.\0" },
};

ccEvMsgData* pcMsg27[48] = {
    pcMsg27_00,
    pcMsg27_10,
    pcMsg27_20,
    pcMsg27_01,
    pcMsg27_11,
    pcMsg27_21,
    pcMsg27_02,
    pcMsg27_12,
    pcMsg27_22,
    pcMsg27_03,
    pcMsg27_13,
    pcMsg27_23,
    pcMsg27_04,
    pcMsg27_14,
    pcMsg27_24,
    pcMsg27_05,
    pcMsg27_15,
    pcMsg27_25,
    pcMsg27_06,
    pcMsg27_16,
    pcMsg27_26,
    pcMsg27_07,
    pcMsg27_17,
    pcMsg27_27,
    pcMsg27_01,
    pcMsg27_01,
    pcMsg27_01,
    pcMsg27_01,
    pcMsg27_01,
    pcMsg27_01,
    pcMsg27_01,
    pcMsg27_01,
    pcMsg27_01,
    pcMsg27_01,
    pcMsg27_01,
    pcMsg27_01,
    pcMsg27_01,
    pcMsg27_01,
    pcMsg27_01,
    pcMsg27_01,
    pcMsg27_01,
    pcMsg27_01,
    pcMsg27_01,
    pcMsg27_01,
    pcMsg27_01,
    pcMsg27_01,
    pcMsg27_01,
    pcMsg27_01,
};

ccEvMsgData pcMsg28_00[1] = {
    { 0x100, 0, "Oh, hi.\0\0\0" },
};

ccEvMsgData pcMsg28_10[2] = {
    { 0x1, 0, "After speaking with you, I yearn\0to do some research....\0\0" },
    { 0, 0, "That is all that is on my mind\0right now. I shall speak with you\0later.\0" },
};

ccEvMsgData pcMsg28_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg28_01[1] = {
    { 0, 0, "This is my first online game, so\0I don't quite get it yet...\0\0" },
};

ccEvMsgData pcMsg28_11[1] = {
    { 0, 0, "I'm a bio major, so I'm basically\0computer illiterate.\0\0" },
};

ccEvMsgData pcMsg28_21[1] = {
    { 0, 0, "This is something that's been on\0my mind for a while. Why are\0there only 5 grades, from A-F?\0" },
};

ccEvMsgData pcMsg28_02[1] = {
    { 0, 0, "I hadn't used keywords until\0recently.\0\0" },
};

ccEvMsgData pcMsg28_12[2] = {
    { 0x1, 0, "Hmmm...I'm amazed at the\0evolutionary structure of the\0organisms in this world.\0" },
    { 0, 0, "How do monsters reproduce?\0I'd love to write a thesis\0on this topic.\0" },
};

ccEvMsgData pcMsg28_22[2] = {
    { 0x1, 0, "I've never talked to someone\0of the opposite sex since\0I've been studying my whole life.\0" },
    { 0, 0, "This is embarrassing, but I hope\0this can lead to something in the\0future.\0" },
};

ccEvMsgData pcMsg28_03[1] = {
    { 0, 0, "I was really shocked when the\0server crashed.\0\0" },
};

ccEvMsgData pcMsg28_13[2] = {
    { 0x1, 0, "How does a server crash?\0Is someone driving it or something?\0What happens?\0" },
    { 0, 0, "What?! That's not it?!\0How embarrassing!\0I really don't know anything.\0" },
};

ccEvMsgData pcMsg28_23[2] = {
    { 0x1, 0, "What threw me off was that the\0girl I spoke to yesterday was\0actually a guy!\0" },
    { 0, 0, "This is too intense!\0What is the world coming to?!\0But this is why we conduct research.\0" },
};

ccEvMsgData pcMsg28_04[1] = {
    { 0, 0, "I've never even gone into \x83\xA9 area\0yet. The enemies sounds stronger\0over there.\0" },
};

ccEvMsgData pcMsg28_14[1] = {
    { 0, 0, "I've never even gone into \x83\xA9 area\0yet. The enemies sounds stronger\0over there.\0" },
};

ccEvMsgData pcMsg28_24[1] = {
    { 0, 0, "I've never even gone into \x83\xA9 area\0yet. The enemies sounds stronger\0over there.\0" },
};

ccEvMsgData pcMsg28_06[1] = {
    { 0, 0, "Just a virus from a hacker has\0this much effect on the game?\0\0" },
};

ccEvMsgData pcMsg28_16[1] = {
    { 0, 0, "Just a virus from a hacker has\0this much effect on the game?\0\0" },
};

ccEvMsgData pcMsg28_26[1] = {
    { 0, 0, "Just a virus from a hacker has\0this much effect on the game?\0\0" },
};

ccEvMsgData pcMsg28_07[1] = {
    { 0, 0, "I wonder...\0What was going on...\0\0" },
};

ccEvMsgData pcMsg28_17[1] = {
    { 0, 0, "I wonder...\0What was going on...\0\0" },
};

ccEvMsgData pcMsg28_27[1] = {
    { 0, 0, "I wonder...\0What was going on...\0\0" },
};

ccEvMsgData* pcMsg28[48] = {
    pcMsg28_00,
    pcMsg28_10,
    pcMsg28_20,
    pcMsg28_01,
    pcMsg28_11,
    pcMsg28_21,
    pcMsg28_02,
    pcMsg28_12,
    pcMsg28_22,
    pcMsg28_03,
    pcMsg28_13,
    pcMsg28_23,
    pcMsg28_04,
    pcMsg28_14,
    pcMsg28_24,
    pcMsg28_04,
    pcMsg28_14,
    pcMsg28_24,
    pcMsg28_06,
    pcMsg28_16,
    pcMsg28_26,
    pcMsg28_07,
    pcMsg28_17,
    pcMsg28_27,
    pcMsg28_01,
    pcMsg28_01,
    pcMsg28_01,
    pcMsg28_01,
    pcMsg28_01,
    pcMsg28_01,
    pcMsg28_01,
    pcMsg28_01,
    pcMsg28_01,
    pcMsg28_01,
    pcMsg28_01,
    pcMsg28_01,
    pcMsg28_01,
    pcMsg28_01,
    pcMsg28_01,
    pcMsg28_01,
    pcMsg28_01,
    pcMsg28_01,
    pcMsg28_01,
    pcMsg28_01,
    pcMsg28_01,
    pcMsg28_01,
    pcMsg28_01,
    pcMsg28_01,
};

ccEvMsgData pcMsg29_00[1] = {
    { 0x100, 0, "Hi there.\0\0\0" },
};

ccEvMsgData pcMsg29_10[2] = {
    { 0x1, 0, ".....................\0\0\0" },
    { 0, 0, "Sorry...! The server...i..s...\0do..wn...again...I'll...t...alk\0...to...you...la...ter.\0" },
};

ccEvMsgData pcMsg29_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg29_01[1] = {
    { 0, 0, "I feel like I'm going to the\0same place over and over again...\0\0" },
};

ccEvMsgData pcMsg29_11[1] = {
    { 0, 0, "When I told Yuckey that I liked\0curry, she just said, \"Oh\".\0What does that mean?\0" },
};

ccEvMsgData pcMsg29_21[1] = {
    { 0, 0, "When I told Yuckey that I liked\0bread, she just said, \"Oh\".\0What does that mean?\0" },
};

ccEvMsgData pcMsg29_02[1] = {
    { 0, 0, "Do you know about the Zeit \0Statue on the Board? I'm really\0getting into it these days.\0" },
};

ccEvMsgData pcMsg29_12[1] = {
    { 0, 0, "I got a great item!\0I'm soooo happy!\0\0" },
};

ccEvMsgData pcMsg29_22[1] = {
    { 0, 0, "I saw Balmung a while ago.\0I'd love to have those wings of his...\0\0" },
};

ccEvMsgData pcMsg29_03[1] = {
    { 0, 0, "So that's a server problem...\0I thought it was my computer...\0\0" },
};

ccEvMsgData pcMsg29_13[1] = {
    { 0, 0, "The server problem is scary,\0but my machine at home is acting\0up. I hope THAT doesn't crash!\0" },
};

ccEvMsgData pcMsg29_23[2] = {
    { 0x1, 0, "I heard Balmung can fly with\0those wings. Is that true?\0\0" },
    { 0, 0, "If so, I really envy him...\0\0\0" },
};

ccEvMsgData pcMsg29_04[1] = {
    { 0, 0, "Since they reopened the \x83\xA9 server,\0we might get more players.\0\0" },
};

ccEvMsgData pcMsg29_14[1] = {
    { 0, 0, "Since they reopened the \x83\xA9 server,\0we might get more players.\0\0" },
};

ccEvMsgData pcMsg29_24[1] = {
    { 0, 0, "Since they reopened the \x83\xA9 server,\0we might get more players.\0\0" },
};

ccEvMsgData pcMsg29_05[1] = {
    { 0, 0, "The rare item I got went bye bye\0when the server crashed :-(\0\0" },
};

ccEvMsgData pcMsg29_15[1] = {
    { 0, 0, "The rare item I got went bye bye\0when the server crashed :-(\0\0" },
};

ccEvMsgData pcMsg29_25[1] = {
    { 0, 0, "The rare item I got went bye bye\0when the server crashed :-(\0\0" },
};

ccEvMsgData pcMsg29_06[1] = {
    { 0, 0, "Maybe it's not a good idea to\0be playing right now...\0\0" },
};

ccEvMsgData pcMsg29_16[1] = {
    { 0, 0, "Maybe it's not a good idea to\0be playing right now...\0\0" },
};

ccEvMsgData pcMsg29_26[1] = {
    { 0, 0, "Maybe it's not a good idea to\0be playing right now...\0\0" },
};

ccEvMsgData pcMsg29_07[1] = {
    { 0, 0, "All right.\0I'm gonna release everything I\0stored up till now and have fun!\0" },
};

ccEvMsgData pcMsg29_17[1] = {
    { 0, 0, "All right.\0I'm gonna release everything I\0stored up till now and have fun!\0" },
};

ccEvMsgData pcMsg29_27[1] = {
    { 0, 0, "All right.\0I'm gonna release everything I\0stored up till now and have fun!\0" },
};

ccEvMsgData* pcMsg29[48] = {
    pcMsg29_00,
    pcMsg29_10,
    pcMsg29_20,
    pcMsg29_01,
    pcMsg29_11,
    pcMsg29_21,
    pcMsg29_02,
    pcMsg29_12,
    pcMsg29_22,
    pcMsg29_03,
    pcMsg29_13,
    pcMsg29_23,
    pcMsg29_04,
    pcMsg29_14,
    pcMsg29_24,
    pcMsg29_05,
    pcMsg29_15,
    pcMsg29_25,
    pcMsg29_06,
    pcMsg29_16,
    pcMsg29_26,
    pcMsg29_07,
    pcMsg29_17,
    pcMsg29_27,
    pcMsg29_01,
    pcMsg29_01,
    pcMsg29_01,
    pcMsg29_01,
    pcMsg29_01,
    pcMsg29_01,
    pcMsg29_01,
    pcMsg29_01,
    pcMsg29_01,
    pcMsg29_01,
    pcMsg29_01,
    pcMsg29_01,
    pcMsg29_01,
    pcMsg29_01,
    pcMsg29_01,
    pcMsg29_01,
    pcMsg29_01,
    pcMsg29_01,
    pcMsg29_01,
    pcMsg29_01,
    pcMsg29_01,
    pcMsg29_01,
    pcMsg29_01,
    pcMsg29_01,
};

ccEvMsgData pcMsg30_00[1] = {
    { 0x100, 0, "How's it going?\0\0\0" },
};

ccEvMsgData pcMsg30_10[1] = {
    { 0, 0, "So... can I interest you in\0purchasing a cat ear book that I\0made? I think you'll like it.\0" },
};

ccEvMsgData pcMsg30_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg30_01[1] = {
    { 0, 0, "They say there's a keyword that\0controls the difficulty of the\0area... I knew that.\0" },
};

ccEvMsgData pcMsg30_11[1] = {
    { 0, 0, "Hey, I'm a pro when it comes to\0cats. I hope there's a bunch of 'em\0in \"The World.\"\0" },
};

ccEvMsgData pcMsg30_21[1] = {
    { 0, 0, "Group magazine! Cool!\0You can meet a lot of cool\0people through something like this.\0" },
};

ccEvMsgData pcMsg30_02[1] = {
    { 0, 0, "They say there's a spring that\0will power up items...\0...I knew that.\0" },
};

ccEvMsgData pcMsg30_12[1] = {
    { 0, 0, "Ain't there a cat player?!\0I wanna do that too...\0Do you know how?\0" },
};

ccEvMsgData pcMsg30_22[2] = {
    { 0x1, 0, "I work on the same magazine, but\0what he writes about is really\0racy, you know?\0" },
    { 0, 0, "Well, I really shouldn't be\0the one to talk... Hahaha.\0\0" },
};

ccEvMsgData pcMsg30_03[1] = {
    { 0, 0, "They say the good items are\0by the Zeit Statue...\0...I knew that.\0" },
};

ccEvMsgData pcMsg30_13[1] = {
    { 0, 0, "I'm a cat!\0A pro cat!\0Right, Beni?\0" },
};

ccEvMsgData pcMsg30_23[2] = {
    { 0x1, 0, "The deadline's close for the\0magazine. He'd better hurry with\0his script...\0" },
    { 0, 0, "Well, I need to finish my script\0too, so I'd better shut up and\0get to work.\0" },
};

ccEvMsgData pcMsg30_04[1] = {
    { 0, 0, "They say there are better items\0in the un-opened servers...\0...I knew that.\0" },
};

ccEvMsgData pcMsg30_14[1] = {
    { 0, 0, "They say there are better items\0in the un-opened servers...\0...I knew that.\0" },
};

ccEvMsgData pcMsg30_24[1] = {
    { 0, 0, "They say there are better items\0in the un-opened servers...\0...I knew that.\0" },
};

ccEvMsgData pcMsg30_05[1] = {
    { 0, 0, "They say there are items you \0can only get by trading...\0...I knew that.\0" },
};

ccEvMsgData pcMsg30_15[1] = {
    { 0, 0, "They say there are items you \0can only get by trading...\0...I knew that.\0" },
};

ccEvMsgData pcMsg30_25[1] = {
    { 0, 0, "They say there are items you \0can only get by trading...\0...I knew that.\0" },
};

ccEvMsgData pcMsg30_06[1] = {
    { 0, 0, "They say there are skills only\0from event related items...\0...I knew that.\0" },
};

ccEvMsgData pcMsg30_16[1] = {
    { 0, 0, "They say there are skills only\0from event related items...\0...I knew that.\0" },
};

ccEvMsgData pcMsg30_26[1] = {
    { 0, 0, "They say there are skills only\0from event related items...\0...I knew that.\0" },
};

ccEvMsgData pcMsg30_07[1] = {
    { 0, 0, "...You know...\0\"The World\" is okay, but I like\0the cat chasing game too...\0" },
};

ccEvMsgData pcMsg30_17[1] = {
    { 0, 0, "...You know...\0\"The World\" is okay, but I like\0the cat chasing game too...\0" },
};

ccEvMsgData pcMsg30_27[1] = {
    { 0, 0, "...You know...\0\"The World\" is okay, but I like\0the cat chasing game too...\0" },
};

ccEvMsgData* pcMsg30[45] = {
    pcMsg30_00,
    pcMsg30_10,
    pcMsg30_20,
    pcMsg30_01,
    pcMsg30_11,
    pcMsg30_21,
    pcMsg30_02,
    pcMsg30_12,
    pcMsg30_22,
    pcMsg30_03,
    pcMsg30_13,
    pcMsg30_23,
    pcMsg30_04,
    pcMsg30_14,
    pcMsg30_24,
    pcMsg30_05,
    pcMsg30_15,
    pcMsg30_25,
    pcMsg30_06,
    pcMsg30_16,
    pcMsg30_26,
    pcMsg30_07,
    pcMsg30_17,
    pcMsg30_27,
    pcMsg30_01,
    pcMsg30_01,
    pcMsg30_01,
    pcMsg30_01,
    pcMsg30_01,
    pcMsg30_01,
    pcMsg30_01,
    pcMsg30_01,
    pcMsg30_01,
    pcMsg30_01,
    pcMsg30_01,
    pcMsg30_01,
    pcMsg30_01,
    pcMsg30_01,
    pcMsg30_01,
    pcMsg30_01,
    pcMsg30_01,
    pcMsg30_01,
    pcMsg30_01,
    pcMsg30_01,
    pcMsg30_01,
};

ccEvMsgData pcMsg31_00[1] = {
    { 0x100, 0, "My goal!\0Conquer 10 areas in one day!!\0\0" },
};

ccEvMsgData pcMsg31_10[2] = {
    { 0x1, 0, "Now I shall excuse myself since\0I am in the midst of writing a\0love letter to my beloved Alicia.\0" },
    { 0, 0, "Please refrain from communicating\0my true feelings about her.\0\x81" "eTis embarrassing.\0" },
};

ccEvMsgData pcMsg31_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg31_01[1] = {
    { 0, 0, "I went to a slightly higher level\0area and got wiped out... I have\0a long ways to go.\0" },
};

ccEvMsgData pcMsg31_11[1] = {
    { 0, 0, "Oooh, I get so excited when I visit\0cat web pages...\0\0" },
};

ccEvMsgData pcMsg31_21[2] = {
    { 0x1, 0, "I was given an assignment for the\0magazine, but it has become\0racy. 'Tis OK, I hope...\0" },
    { 0, 0, "But if I send this, Mutsuki shall\0be furious. I shall use my ninja\0skills to tone it down a bit.\0" },
};

ccEvMsgData pcMsg31_02[1] = {
    { 0, 0, "I've heard of a famous player\0called Orca. I wish I could play\0with him.\0" },
};

ccEvMsgData pcMsg31_12[2] = {
    { 0x1, 0, "Oh, sometimes when I run into\0Alicia and Stare, I get\0butterflies in my stomach.\0" },
    { 0, 0, "\x81" "eTis love, I believe.\0\0\0" },
};

ccEvMsgData pcMsg31_22[1] = {
    { 0, 0, "Hmm... my cat ear comics... I wish\0to have the famous Orca read\0through them...\0" },
};

ccEvMsgData pcMsg31_03[1] = {
    { 0, 0, "I lost my data when the server\0crashed.\0\0" },
};

ccEvMsgData pcMsg31_13[2] = {
    { 0x1, 0, "Hmmm, how I'd like to\0use my ninja skills to...\0\0" },
    { 0, 0, "Oh! You mustn't listen to this!\0\0\0" },
};

ccEvMsgData pcMsg31_23[2] = {
    { 0x1, 0, "Yes indeed! I can blame the late\0script on the server crashing!\0\0" },
    { 0, 0, "Only then, shall Mutsuki refrain\0from complaining.\0\0" },
};

ccEvMsgData pcMsg31_04[1] = {
    { 0, 0, "\x83\xA9 server opened so I'm going to\0play like there's no tomorrow.\0\0" },
};

ccEvMsgData pcMsg31_14[1] = {
    { 0, 0, "\x83\xA9 server opened so I'm going to\0play like there's no tomorrow.\0\0" },
};

ccEvMsgData pcMsg31_24[1] = {
    { 0, 0, "\x83\xA9 server opened so I'm going to\0play like there's no tomorrow.\0\0" },
};

ccEvMsgData pcMsg31_05[1] = {
    { 0, 0, "There seems to be quite a lot\0of server problems lately...\0\0" },
};

ccEvMsgData pcMsg31_15[1] = {
    { 0, 0, "There seems to be quite a lot\0of server problems lately...\0\0" },
};

ccEvMsgData pcMsg31_25[1] = {
    { 0, 0, "There seems to be quite a lot\0of server problems lately...\0\0" },
};

ccEvMsgData pcMsg31_06[1] = {
    { 0, 0, "These hackers are quite an\0inconvenience...\0\0" },
};

ccEvMsgData pcMsg31_16[1] = {
    { 0, 0, "These hackers are quite an\0inconvenience...\0\0" },
};

ccEvMsgData pcMsg31_26[1] = {
    { 0, 0, "These hackers are quite an\0inconvenience...\0\0" },
};

ccEvMsgData pcMsg31_07[1] = {
    { 0, 0, "I'm going to play with renewed\0spirits!!\0\0" },
};

ccEvMsgData pcMsg31_17[1] = {
    { 0, 0, "I'm going to play with renewed\0spirits!!\0\0" },
};

ccEvMsgData pcMsg31_27[1] = {
    { 0, 0, "I'm going to play with renewed\0spirits!!\0\0" },
};

ccEvMsgData* pcMsg31[48] = {
    pcMsg31_00,
    pcMsg31_10,
    pcMsg31_20,
    pcMsg31_01,
    pcMsg31_11,
    pcMsg31_21,
    pcMsg31_02,
    pcMsg31_12,
    pcMsg31_22,
    pcMsg31_03,
    pcMsg31_13,
    pcMsg31_23,
    pcMsg31_04,
    pcMsg31_14,
    pcMsg31_24,
    pcMsg31_05,
    pcMsg31_15,
    pcMsg31_25,
    pcMsg31_06,
    pcMsg31_16,
    pcMsg31_26,
    pcMsg31_07,
    pcMsg31_17,
    pcMsg31_27,
    pcMsg31_01,
    pcMsg31_01,
    pcMsg31_01,
    pcMsg31_01,
    pcMsg31_01,
    pcMsg31_01,
    pcMsg31_01,
    pcMsg31_01,
    pcMsg31_01,
    pcMsg31_01,
    pcMsg31_01,
    pcMsg31_01,
    pcMsg31_01,
    pcMsg31_01,
    pcMsg31_01,
    pcMsg31_01,
    pcMsg31_01,
    pcMsg31_01,
    pcMsg31_01,
    pcMsg31_01,
    pcMsg31_01,
    pcMsg31_01,
    pcMsg31_01,
    pcMsg31_01,
};

ccEvMsgData pcMsg32_00[1] = {
    { 0x100, 0, "Good afternoon!\0I'm Bell, a Twin Blade!\0\0" },
};

ccEvMsgData pcMsg32_10[1] = {
    { 0, 0, "You... don't know who I am, right?\0What? Uh... oh... um, nothing.\0I think I'm going to shut up now.\0" },
};

ccEvMsgData pcMsg32_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg32_01[1] = {
    { 0, 0, "You just started playing?\0Me too!\0\0" },
};

ccEvMsgData pcMsg32_11[1] = {
    { 0, 0, "Do you watch a lot of TV?\0What do you think about\0those reality shows?\0" },
};

ccEvMsgData pcMsg32_21[1] = {
    { 0, 0, "I'm so busy I don't have time to\0Level UP. This sucks!\0\0" },
};

ccEvMsgData pcMsg32_02[1] = {
    { 0, 0, "Have you heard of Orca?\0He's a really famous player!\0\0" },
};

ccEvMsgData pcMsg32_12[2] = {
    { 0x1, 0, "Did you watch the one\0they did in Australia?\0That was so intense, man!\0" },
    { 0, 0, "I have to admit, I'm kinda\0addicted to those shows.\0\0" },
};

ccEvMsgData pcMsg32_22[2] = {
    { 0x1, 0, "When I'm too busy to play,\0someone else plays my\0character and levels up for me.\0" },
    { 0, 0, "He's unemployed, so he has\0all the time in the world.\0\0" },
};

ccEvMsgData pcMsg32_03[1] = {
    { 0, 0, "There were lots of problems\0when the server crashed...\0\0" },
};

ccEvMsgData pcMsg32_13[1] = {
    { 0, 0, "The rocket session was a blast!\0Were you there?\0\0" },
};

ccEvMsgData pcMsg32_23[1] = {
    { 0, 0, "I heard they have trading\0cards for those reality shows...\0Who buys 'em?!\0" },
};

ccEvMsgData pcMsg32_04[1] = {
    { 0, 0, "\x83\xA9 server is finally open!\0Even if I don't have to go,\0it's exciting!\0" },
};

ccEvMsgData pcMsg32_14[1] = {
    { 0, 0, "\x83\xA9 server is finally open!\0Even if I don't have to go,\0it's exciting!\0" },
};

ccEvMsgData pcMsg32_24[1] = {
    { 0, 0, "\x83\xA9 server is finally open!\0Even if I don't have to go,\0it's exciting!\0" },
};

ccEvMsgData pcMsg32_05[1] = {
    { 0, 0, "After all that work leveling up,\0it's all wasted because of server\0problems!! I'm pissed off!!\0" },
};

ccEvMsgData pcMsg32_15[1] = {
    { 0, 0, "After all that work leveling up,\0it's all wasted because of server\0problems!! I'm pissed off!!\0" },
};

ccEvMsgData pcMsg32_25[1] = {
    { 0, 0, "After all that work leveling up,\0it's all wasted because of server\0problems!! I'm pissed off!!\0" },
};

ccEvMsgData pcMsg32_06[1] = {
    { 0, 0, "Those hackers should stop causing\0problems and play with me!\0\0" },
};

ccEvMsgData pcMsg32_16[1] = {
    { 0, 0, "Those hackers should stop causing\0problems and play with me!\0\0" },
};

ccEvMsgData pcMsg32_26[1] = {
    { 0, 0, "Those hackers should stop causing\0problems and play with me!\0\0" },
};

ccEvMsgData pcMsg32_07[1] = {
    { 0, 0, "Now this is it!\0It's showtime!\0\0" },
};

ccEvMsgData pcMsg32_17[1] = {
    { 0, 0, "Now this is it!\0It's showtime!\0\0" },
};

ccEvMsgData pcMsg32_27[1] = {
    { 0, 0, "Now this is it!\0It's showtime!\0\0" },
};

ccEvMsgData* pcMsg32[48] = {
    pcMsg32_00,
    pcMsg32_10,
    pcMsg32_20,
    pcMsg32_01,
    pcMsg32_11,
    pcMsg32_21,
    pcMsg32_02,
    pcMsg32_12,
    pcMsg32_22,
    pcMsg32_03,
    pcMsg32_13,
    pcMsg32_23,
    pcMsg32_04,
    pcMsg32_14,
    pcMsg32_24,
    pcMsg32_05,
    pcMsg32_15,
    pcMsg32_25,
    pcMsg32_06,
    pcMsg32_16,
    pcMsg32_26,
    pcMsg32_07,
    pcMsg32_17,
    pcMsg32_27,
    pcMsg32_01,
    pcMsg32_01,
    pcMsg32_01,
    pcMsg32_01,
    pcMsg32_01,
    pcMsg32_01,
    pcMsg32_01,
    pcMsg32_01,
    pcMsg32_01,
    pcMsg32_01,
    pcMsg32_01,
    pcMsg32_01,
    pcMsg32_01,
    pcMsg32_01,
    pcMsg32_01,
    pcMsg32_01,
    pcMsg32_01,
    pcMsg32_01,
    pcMsg32_01,
    pcMsg32_01,
    pcMsg32_01,
    pcMsg32_01,
    pcMsg32_01,
    pcMsg32_01,
};

ccEvMsgData pcMsg33_00[1] = {
    { 0x100, 0, "Hah!\0The patrol today feels great!\0\0" },
};

ccEvMsgData pcMsg33_10[1] = {
    { 0, 0, "Yessir! Nothing else to report,\0sir!\0\0" },
};

ccEvMsgData pcMsg33_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg33_01[1] = {
    { 0, 0, "Hah!\0I've taken it upon myself to take\0patrols to make this game safe.\0" },
};

ccEvMsgData pcMsg33_11[1] = {
    { 0, 0, "Oi, I want to become strong\0like the Crimson Knight!\0\0" },
};

ccEvMsgData pcMsg33_21[1] = {
    { 0, 0, "Oi, I love to dance.\0You know, like cossack dancing.\0\0" },
};

ccEvMsgData pcMsg33_02[1] = {
    { 0, 0, "Hah!\0My goal is to become a player\0like Orca!\0" },
};

ccEvMsgData pcMsg33_12[2] = {
    { 0x1, 0, "Oi, there's a weird player\0where I'm stationed...\0I never want to be like that.\0" },
    { 0, 0, "He really should learn a thing\0or two from Orca...\0\0" },
};

ccEvMsgData pcMsg33_22[2] = {
    { 0x1, 0, "Oi!\0What the...?!\0\0" },
    { 0, 0, "There's a rock in my burger!!\0\0\0" },
};

ccEvMsgData pcMsg33_03[1] = {
    { 0, 0, "Hah!\0Even the server crashing can't\0keep me from my patrol...\0" },
};

ccEvMsgData pcMsg33_13[1] = {
    { 0, 0, "Oi, the server didn't crash in\0the meeting room. It crashed\0in \"The World.\"\0" },
};

ccEvMsgData pcMsg33_23[2] = {
    { 0x1, 0, "Oi! Cable modems are\0over the legal speed limit.\0All users will be arrested!\0" },
    { 0, 0, "I'm still using dial-up...\0\0\0" },
};

ccEvMsgData pcMsg33_04[1] = {
    { 0, 0, "Hah!\0I've expanded the patrol now that\0\x83\xA9 server is open.\0" },
};

ccEvMsgData pcMsg33_14[1] = {
    { 0, 0, "Hah!\0I've expanded the patrol now that\0\x83\xA9 server is open.\0" },
};

ccEvMsgData pcMsg33_24[1] = {
    { 0, 0, "Hah!\0I've expanded the patrol now that\0\x83\xA9 server is open.\0" },
};

ccEvMsgData pcMsg33_05[1] = {
    { 0, 0, "Hah!\0Are all the server problems a\0warning?\0" },
};

ccEvMsgData pcMsg33_15[1] = {
    { 0, 0, "Hah!\0Are all the server problems a\0warning?\0" },
};

ccEvMsgData pcMsg33_25[1] = {
    { 0, 0, "Hah!\0Are all the server problems a\0warning?\0" },
};

ccEvMsgData pcMsg33_06[1] = {
    { 0, 0, "Hah!\0I can't believe hackers were\0behind this!\0" },
};

ccEvMsgData pcMsg33_16[1] = {
    { 0, 0, "Hah!\0I can't believe hackers were\0behind this!\0" },
};

ccEvMsgData pcMsg33_26[1] = {
    { 0, 0, "Hah!\0I can't believe hackers were\0behind this!\0" },
};

ccEvMsgData pcMsg33_07[1] = {
    { 0, 0, "Hah! Strange!\0The same old town appears to be\0different for some reason.\0" },
};

ccEvMsgData pcMsg33_17[1] = {
    { 0, 0, "Hah! Strange!\0The same old town appears to be\0different for some reason.\0" },
};

ccEvMsgData pcMsg33_27[1] = {
    { 0, 0, "Hah! Strange!\0The same old town appears to be\0different for some reason.\0" },
};

ccEvMsgData* pcMsg33[48] = {
    pcMsg33_00,
    pcMsg33_10,
    pcMsg33_20,
    pcMsg33_01,
    pcMsg33_11,
    pcMsg33_21,
    pcMsg33_02,
    pcMsg33_12,
    pcMsg33_22,
    pcMsg33_03,
    pcMsg33_13,
    pcMsg33_23,
    pcMsg33_04,
    pcMsg33_14,
    pcMsg33_24,
    pcMsg33_05,
    pcMsg33_15,
    pcMsg33_25,
    pcMsg33_06,
    pcMsg33_16,
    pcMsg33_26,
    pcMsg33_07,
    pcMsg33_17,
    pcMsg33_27,
    pcMsg33_01,
    pcMsg33_01,
    pcMsg33_01,
    pcMsg33_01,
    pcMsg33_01,
    pcMsg33_01,
    pcMsg33_01,
    pcMsg33_01,
    pcMsg33_01,
    pcMsg33_01,
    pcMsg33_01,
    pcMsg33_01,
    pcMsg33_01,
    pcMsg33_01,
    pcMsg33_01,
    pcMsg33_01,
    pcMsg33_01,
    pcMsg33_01,
    pcMsg33_01,
    pcMsg33_01,
    pcMsg33_01,
    pcMsg33_01,
    pcMsg33_01,
    pcMsg33_01,
};

ccEvMsgData pcMsg34_00[1] = {
    { 0x100, 0, "Yo!\0How are you?\0\0" },
};

ccEvMsgData pcMsg34_10[2] = {
    { 0x1, 0, "Hey, if I keep talking to you, my\0fans are gonna get rowdy, see.\0The rule is: 3 minutes per person.\0" },
    { 0, 0, "I'll make sure you'll have some\0time to talk to me in the future.\0Make an appt. with my secretary.\0" },
};

ccEvMsgData pcMsg34_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg34_01[1] = {
    { 0, 0, "Yo, if you got any questions,\0just ask me.\0\0" },
};

ccEvMsgData pcMsg34_11[1] = {
    { 0, 0, "I may not seem like it, but I'm\0an idol in \"The World,\" see?\0\0" },
};

ccEvMsgData pcMsg34_21[1] = {
    { 0, 0, "Add 'see' to the end of your\0sentences and you can talk\0like me, see?\0" },
};

ccEvMsgData pcMsg34_02[1] = {
    { 0, 0, "Yo, Orca is famous, but not\0as much as me.\0\0" },
};

ccEvMsgData pcMsg34_12[1] = {
    { 0, 0, "Balmung is jealous of me 'cuz\0now I get all the attention, see?\0\0" },
};

ccEvMsgData pcMsg34_22[1] = {
    { 0, 0, "This is gonna spread\0like wildfire, see?\0It'll take over the nation, see?\0" },
};

ccEvMsgData pcMsg34_03[1] = {
    { 0, 0, "Yo, server problems are common\0in online games...\0Don't worry about it!\0" },
};

ccEvMsgData pcMsg34_13[1] = {
    { 0, 0, "Last week, there was an event called,\0\"Surround Alue\". I'm so popular, see?\0\0" },
};

ccEvMsgData pcMsg34_23[1] = {
    { 0, 0, "You can say you knew the person\0who started this all, see?\0\0" },
};

ccEvMsgData pcMsg34_04[1] = {
    { 0, 0, "Yo, \x83\xA9 server is open!\0I'm gonna explore all day long!\0\0" },
};

ccEvMsgData pcMsg34_14[1] = {
    { 0, 0, "Yo, \x83\xA9 server is open!\0I'm gonna explore all day long!\0\0" },
};

ccEvMsgData pcMsg34_24[1] = {
    { 0, 0, "Yo, \x83\xA9 server is open!\0I'm gonna explore all day long!\0\0" },
};

ccEvMsgData pcMsg34_05[1] = {
    { 0, 0, "Yo, there's too many server\0problems.\0Think I'm gonna stay low...\0" },
};

ccEvMsgData pcMsg34_15[1] = {
    { 0, 0, "Yo, there's too many server\0problems.\0Think I'm gonna stay low...\0" },
};

ccEvMsgData pcMsg34_25[1] = {
    { 0, 0, "Yo, there's too many server\0problems.\0Think I'm gonna stay low...\0" },
};

ccEvMsgData pcMsg34_06[1] = {
    { 0, 0, "Yo, I just hate hackers!!\0\0\0" },
};

ccEvMsgData pcMsg34_16[1] = {
    { 0, 0, "Yo, I just hate hackers!!\0\0\0" },
};

ccEvMsgData pcMsg34_26[1] = {
    { 0, 0, "Yo, I just hate hackers!!\0\0\0" },
};

ccEvMsgData pcMsg34_07[1] = {
    { 0, 0, "Yo, I get excited when I come\0to \"The World!\"\0\0" },
};

ccEvMsgData pcMsg34_17[1] = {
    { 0, 0, "Yo, I get excited when I come\0to \"The World!\"\0\0" },
};

ccEvMsgData pcMsg34_27[1] = {
    { 0, 0, "Yo, I get excited when I come\0to \"The World!\"\0\0" },
};

ccEvMsgData* pcMsg34[48] = {
    pcMsg34_00,
    pcMsg34_10,
    pcMsg34_20,
    pcMsg34_01,
    pcMsg34_11,
    pcMsg34_21,
    pcMsg34_02,
    pcMsg34_12,
    pcMsg34_22,
    pcMsg34_03,
    pcMsg34_13,
    pcMsg34_23,
    pcMsg34_04,
    pcMsg34_14,
    pcMsg34_24,
    pcMsg34_05,
    pcMsg34_15,
    pcMsg34_25,
    pcMsg34_06,
    pcMsg34_16,
    pcMsg34_26,
    pcMsg34_07,
    pcMsg34_17,
    pcMsg34_27,
    pcMsg34_01,
    pcMsg34_01,
    pcMsg34_01,
    pcMsg34_01,
    pcMsg34_01,
    pcMsg34_01,
    pcMsg34_01,
    pcMsg34_01,
    pcMsg34_01,
    pcMsg34_01,
    pcMsg34_01,
    pcMsg34_01,
    pcMsg34_01,
    pcMsg34_01,
    pcMsg34_01,
    pcMsg34_01,
    pcMsg34_01,
    pcMsg34_01,
    pcMsg34_01,
    pcMsg34_01,
    pcMsg34_01,
    pcMsg34_01,
    pcMsg34_01,
    pcMsg34_01,
};

ccEvMsgData pcMsg35_00[1] = {
    { 0x100, 0, "Bonjour!\0I am Alpha Ichigoro!\0\0" },
};

ccEvMsgData pcMsg35_10[2] = {
    { 0x1, 0, "Ah... I don't understand what you\0say. I study what you say now.\0\0" },
    { 0, 0, "Talk to me later. I go study now.\0Bye.\0\0" },
};

ccEvMsgData pcMsg35_20[1] = {
    { 0x100, 0, "\0\0\0" },
};

ccEvMsgData pcMsg35_01[1] = {
    { 0, 0, "How are you?\0I am just wonderful!\0\0" },
};

ccEvMsgData pcMsg35_11[1] = {
    { 0, 0, "In Italy we have pasta every day!\0Breakfast, lunch, and dinner.\0Pasta, pasta. All day pasta.\0" },
};

ccEvMsgData pcMsg35_21[2] = {
    { 0x1, 0, "I was born in Roma, but live in\0Tokyo. You know Sushi Co.?\0\0" },
    { 0, 0, "I like pasta rolls the best.\0\0\0" },
};

ccEvMsgData pcMsg35_02[1] = {
    { 0, 0, "Oh! Bravo!\0You're the one who was with \0Orca, non?\0" },
};

ccEvMsgData pcMsg35_12[1] = {
    { 0, 0, "Next time, you and Orca eat\0spaghetti I make, si?\0\0" },
};

ccEvMsgData pcMsg35_22[1] = {
    { 0, 0, "Sushi, mangia mangia.\0\0\0" },
};

ccEvMsgData pcMsg35_03[1] = {
    { 0, 0, "It's horrible!\0The server went down!\0I'm not going to stay long.\0" },
};

ccEvMsgData pcMsg35_13[2] = {
    { 0x1, 0, "I am homesick little bit...\0How do I say...\0Ah... OK. I am OK.\0" },
    { 0, 0, "I hope my parents OK too...\0\0\0" },
};

ccEvMsgData pcMsg35_23[1] = {
    { 0, 0, "I am OK, but server not OK.\0I eat sushi to be happy now.\0Peanut butter and jam sushi!\0" },
};

ccEvMsgData pcMsg35_04[1] = {
    { 0, 0, "Bravo! Bravissimo!\0\x83\xA9 server is open for business!\0My passion is burning new!\0" },
};

ccEvMsgData pcMsg35_14[1] = {
    { 0, 0, "Bravo! Bravissimo!\0\x83\xA9 server is open for business!\0My passion is burning new!\0" },
};

ccEvMsgData pcMsg35_24[1] = {
    { 0, 0, "Bravo! Bravissimo!\0\x83\xA9 server is open for business!\0My passion is burning new!\0" },
};

ccEvMsgData pcMsg35_05[1] = {
    { 0, 0, "Lately, I am worried.\0I wonder if we can return to the\0good old days of \"The World\"...\0" },
};

ccEvMsgData pcMsg35_15[1] = {
    { 0, 0, "Lately, I am worried.\0I wonder if we can return to the\0good old days of \"The World\"...\0" },
};

ccEvMsgData pcMsg35_25[1] = {
    { 0, 0, "Lately, I am worried.\0I wonder if we can return to the\0good old days of \"The World\"...\0" },
};

ccEvMsgData pcMsg35_06[1] = {
    { 0, 0, "Lately, I am worried.\0I wonder if we can return to the\0good old days of \"The World\"...\0" },
};

ccEvMsgData pcMsg35_16[1] = {
    { 0, 0, "Lately, I am worried.\0I wonder if we can return to the\0good old days of \"The World\"...\0" },
};

ccEvMsgData pcMsg35_26[1] = {
    { 0, 0, "Lately, I am worried.\0I wonder if we can return to the\0good old days of \"The World\"...\0" },
};

ccEvMsgData pcMsg35_07[1] = {
    { 0, 0, "Grazie to you!\0Grazie to ALL of you!\0\0" },
};

ccEvMsgData pcMsg35_17[1] = {
    { 0, 0, "Grazie to you!\0Grazie to ALL of you!\0\0" },
};

ccEvMsgData pcMsg35_27[1] = {
    { 0, 0, "Grazie to you!\0Grazie to ALL of you!\0\0" },
};

ccEvMsgData* pcMsg35[48] = {
    pcMsg35_00,
    pcMsg35_10,
    pcMsg35_20,
    pcMsg35_01,
    pcMsg35_11,
    pcMsg35_21,
    pcMsg35_02,
    pcMsg35_12,
    pcMsg35_22,
    pcMsg35_03,
    pcMsg35_13,
    pcMsg35_23,
    pcMsg35_04,
    pcMsg35_14,
    pcMsg35_24,
    pcMsg35_05,
    pcMsg35_15,
    pcMsg35_25,
    pcMsg35_06,
    pcMsg35_16,
    pcMsg35_26,
    pcMsg35_07,
    pcMsg35_17,
    pcMsg35_27,
    pcMsg35_01,
    pcMsg35_01,
    pcMsg35_01,
    pcMsg35_01,
    pcMsg35_01,
    pcMsg35_01,
    pcMsg35_01,
    pcMsg35_01,
    pcMsg35_01,
    pcMsg35_01,
    pcMsg35_01,
    pcMsg35_01,
    pcMsg35_01,
    pcMsg35_01,
    pcMsg35_01,
    pcMsg35_01,
    pcMsg35_01,
    pcMsg35_01,
    pcMsg35_01,
    pcMsg35_01,
    pcMsg35_01,
    pcMsg35_01,
    pcMsg35_01,
    pcMsg35_01,
};

// Town players' messages
ccEvMsgData tpcMsg0_01[1] = {
    { 0x100, 0, "Do you want to trade?\0\0\0" },
};

ccEvMsgData* tpcMsg0[1] = { tpcMsg0_01 };

ccEvMsgData tpcMsg1_01[1] = {
    { 0x100, 0, "Do you want to trade?\0\0\0" },
};

ccEvMsgData* tpcMsg1[1] = { tpcMsg1_01 };

ccEvMsgData tpcMsg2_01[1] = {
    { 0x100, 0, "Do you want to trade?\0\0\0" },
};

ccEvMsgData* tpcMsg2[1] = { tpcMsg2_01 };

ccEvMsgData tpcMsg3_01[1] = {
    { 0x100, 0, "Do you want to trade?\0\0\0" },
};

ccEvMsgData* tpcMsg3[1] = { tpcMsg3_01 };

ccEvMsgData tpcMsg4_01[1] = {
    { 0x100, 0, "Do you want to trade?\0\0\0" },
};

ccEvMsgData* tpcMsg4[1] = { tpcMsg4_01 };

ccEvMsgData tpcMsg5_01[1] = {
    { 0x100, 0, "Do you want to trade?\0\0\0" },
};

ccEvMsgData* tpcMsg5[1] = { tpcMsg5_01 };

ccEvMsgData tpcMsg6_01[1] = {
    { 0x100, 0, "Do you want to trade?\0\0\0" },
};

ccEvMsgData* tpcMsg6[1] = { tpcMsg6_01 };

ccEvMsgData tpcMsg7_01[1] = {
    { 0x100, 0, "Do you want to trade?\0\0\0" },
};

ccEvMsgData* tpcMsg7[1] = { tpcMsg7_01 };

// Unused; retail's link dropped them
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
    { 0x100, 0, "There's never a dull moment\0with you.\0\0" },
    { 0, 0, "I can't wait to see the power\0of the bracelet today.\0\0" },
};

ccEvMsgData spcMsg1_02[2] = {
    { 0x100, 0, "Zere z neve rad ull mom ant\0with u.\0\0" },
    { 0, 0, "Eye kant weight two C zap ower\0of zah brace let 2 dei.\0\0" },
};

ccEvMsgData* spcMsg1[15] = {
    spcMsg1_01,
    spcMsg1_02,
    spcMsg1_01,
    spcMsg1_01,
    spcMsg1_01,
    spcMsg1_01,
    spcMsg1_01,
    spcMsg1_01,
    spcMsg1_01,
    spcMsg1_01,
    spcMsg1_01,
    spcMsg1_01,
    spcMsg1_01,
    spcMsg1_01,
    spcMsg1_01,
};

ccEvMsgData spcMsg2_01[2] = {
    { 0x100, 0, "Yo!\0Got used to the game yet?\0\0" },
    { 0, 0, "Don't worry.\0I got your back!\0\0" },
};

ccEvMsgData* spcMsg2[15] = {
    spcMsg2_01,
    spcMsg2_01,
    spcMsg2_01,
    spcMsg2_01,
    spcMsg2_01,
    spcMsg2_01,
    spcMsg2_01,
    spcMsg2_01,
    spcMsg2_01,
    spcMsg2_01,
    spcMsg2_01,
    spcMsg2_01,
    spcMsg2_01,
    spcMsg2_01,
    spcMsg2_01,
};

ccEvMsgData spcMsg3_01[2] = {
    { 0x100, 0, "What, you got a problem?\0\0\0" },
    { 0, 0, "Don't wander too far ahead.\0You're weak, you know.\0\0" },
};

ccEvMsgData* spcMsg3[15] = {
    spcMsg3_01,
    spcMsg3_01,
    spcMsg3_01,
    spcMsg3_01,
    spcMsg3_01,
    spcMsg3_01,
    spcMsg3_01,
    spcMsg3_01,
    spcMsg3_01,
    spcMsg3_01,
    spcMsg3_01,
    spcMsg3_01,
    spcMsg3_01,
    spcMsg3_01,
    spcMsg3_01,
};

ccEvMsgData spcMsg4_01[2] = {
    { 0x100, 0, "Hey, what's wrong?\0\0\0" },
    { 0, 0, "If you got swords, give them\0to me, all right?\0\0" },
};

ccEvMsgData* spcMsg4[15] = {
    spcMsg4_01,
    spcMsg4_01,
    spcMsg4_01,
    spcMsg4_01,
    spcMsg4_01,
    spcMsg4_01,
    spcMsg4_01,
    spcMsg4_01,
    spcMsg4_01,
    spcMsg4_01,
    spcMsg4_01,
    spcMsg4_01,
    spcMsg4_01,
    spcMsg4_01,
    spcMsg4_01,
};

ccEvMsgData spcMsg5_01[2] = {
    { 0x100, 0, "Hi there!\0Want my autograph?\0\0" },
    { 0, 0, "Don't hate me because\0I'm beautiful.\0\0" },
};

ccEvMsgData* spcMsg5[15] = {
    spcMsg5_01,
    spcMsg5_01,
    spcMsg5_01,
    spcMsg5_01,
    spcMsg5_01,
    spcMsg5_01,
    spcMsg5_01,
    spcMsg5_01,
    spcMsg5_01,
    spcMsg5_01,
    spcMsg5_01,
    spcMsg5_01,
    spcMsg5_01,
    spcMsg5_01,
    spcMsg5_01,
};

ccEvMsgData spcMsg6_01[2] = {
    { 0x100, 0, "How are you faring?\0\0\0" },
    { 0, 0, "Be on guard even against weak\0enemies.\0\0" },
};

ccEvMsgData* spcMsg6[15] = {
    spcMsg6_01,
    spcMsg6_01,
    spcMsg6_01,
    spcMsg6_01,
    spcMsg6_01,
    spcMsg6_01,
    spcMsg6_01,
    spcMsg6_01,
    spcMsg6_01,
    spcMsg6_01,
    spcMsg6_01,
    spcMsg6_01,
    spcMsg6_01,
    spcMsg6_01,
    spcMsg6_01,
};

ccEvMsgData spcMsg7_01[2] = {
    { 0x100, 0, "...oh.\0\0\0" },
    { 0, 0, "I must become... stronger.\0\0\0" },
};

ccEvMsgData* spcMsg7[15] = {
    spcMsg7_01,
    spcMsg7_01,
    spcMsg7_01,
    spcMsg7_01,
    spcMsg7_01,
    spcMsg7_01,
    spcMsg7_01,
    spcMsg7_01,
    spcMsg7_01,
    spcMsg7_01,
    spcMsg7_01,
    spcMsg7_01,
    spcMsg7_01,
    spcMsg7_01,
    spcMsg7_01,
};

ccEvMsgData spcMsg8_01[2] = {
    { 0x100, 0, "Oh, he of fair eyes!\0Do you wish me to lend you\0my courage?\0" },
    { 0, 0, "Give me your rare items, and be\0rewarded with my gratitude!\0\0" },
};

ccEvMsgData* spcMsg8[16] = {
    spcMsg8_01,
    spcMsg8_01,
    spcMsg8_01,
    spcMsg8_01,
    spcMsg8_01,
    spcMsg8_01,
    spcMsg8_01,
    spcMsg8_01,
    spcMsg8_01,
    spcMsg8_01,
    spcMsg8_01,
    spcMsg8_01,
    spcMsg8_01,
    spcMsg8_01,
    spcMsg8_01,
    spcMsg8_01,
};

ccEvMsgData spcMsg9_01[2] = {
    { 0x100, 0, "Now then,\0what can I do for you?\0\0" },
    { 0, 0, "We could make a trade,\0if you like.\0\0" },
};

ccEvMsgData* spcMsg9[16] = {
    spcMsg9_01,
    spcMsg9_01,
    spcMsg9_01,
    spcMsg9_01,
    spcMsg9_01,
    spcMsg9_01,
    spcMsg9_01,
    spcMsg9_01,
    spcMsg9_01,
    spcMsg9_01,
    spcMsg9_01,
    spcMsg9_01,
    spcMsg9_01,
    spcMsg9_01,
    spcMsg9_01,
    spcMsg9_01,
};

ccEvMsgData spcMsg10_01[2] = {
    { 0x100, 0, "Yes, what is it?\0\0\0" },
    { 0, 0, "I wonder if Mia is having fun?\0\0\0" },
};

ccEvMsgData* spcMsg10[16] = {
    spcMsg10_01,
    spcMsg10_01,
    spcMsg10_01,
    spcMsg10_01,
    spcMsg10_01,
    spcMsg10_01,
    spcMsg10_01,
    spcMsg10_01,
    spcMsg10_01,
    spcMsg10_01,
    spcMsg10_01,
    spcMsg10_01,
    spcMsg10_01,
    spcMsg10_01,
    spcMsg10_01,
    spcMsg10_01,
};

ccEvMsgData spcMsg11_01[2] = {
    { 0x100, 0, "Yes!\0Can I help you?\0\0" },
    { 0, 0, "I hope we can get a lot stronger!\0\0\0" },
};

ccEvMsgData* spcMsg11[16] = {
    spcMsg11_01,
    spcMsg11_01,
    spcMsg11_01,
    spcMsg11_01,
    spcMsg11_01,
    spcMsg11_01,
    spcMsg11_01,
    spcMsg11_01,
    spcMsg11_01,
    spcMsg11_01,
    spcMsg11_01,
    spcMsg11_01,
    spcMsg11_01,
    spcMsg11_01,
    spcMsg11_01,
    spcMsg11_01,
};

ccEvMsgData spcMsg12_01[2] = {
    { 0x100, 0, "Yeah, something wrong?\0\0\0" },
    { 0, 0, "Since we're here, I'll accept\0a gift.\0\0" },
};

ccEvMsgData* spcMsg12[16] = {
    spcMsg12_01,
    spcMsg12_01,
    spcMsg12_01,
    spcMsg12_01,
    spcMsg12_01,
    spcMsg12_01,
    spcMsg12_01,
    spcMsg12_01,
    spcMsg12_01,
    spcMsg12_01,
    spcMsg12_01,
    spcMsg12_01,
    spcMsg12_01,
    spcMsg12_01,
    spcMsg12_01,
    spcMsg12_01,
};

ccEvMsgData spcMsg13_01[2] = {
    { 0x100, 0, "What?\0\0\0" },
    { 0, 0, "I have nothing to say.\0\0\0" },
};

ccEvMsgData* spcMsg13[16] = {
    spcMsg13_01,
    spcMsg13_01,
    spcMsg13_01,
    spcMsg13_01,
    spcMsg13_01,
    spcMsg13_01,
    spcMsg13_01,
    spcMsg13_01,
    spcMsg13_01,
    spcMsg13_01,
    spcMsg13_01,
    spcMsg13_01,
    spcMsg13_01,
    spcMsg13_01,
    spcMsg13_01,
    spcMsg13_01,
};

ccEvMsgData spcMsg14_01[2] = {
    { 0x100, 0, "Yes, how may I help you?\0\0\0" },
    { 0, 0, "Because of you, I no longer\0get lost.\0\0" },
};

ccEvMsgData* spcMsg14[16] = {
    spcMsg14_01,
    spcMsg14_01,
    spcMsg14_01,
    spcMsg14_01,
    spcMsg14_01,
    spcMsg14_01,
    spcMsg14_01,
    spcMsg14_01,
    spcMsg14_01,
    spcMsg14_01,
    spcMsg14_01,
    spcMsg14_01,
    spcMsg14_01,
    spcMsg14_01,
    spcMsg14_01,
    spcMsg14_01,
};

ccEvMsgData spcMsg15_01[2] = {
    { 0x100, 0, "Yeah?\0What's up?\0\0" },
    { 0, 0, "What, you wanna trade something?\0Better not give me any junk!\0\0" },
};

ccEvMsgData* spcMsg15[16] = {
    spcMsg15_01,
    spcMsg15_01,
    spcMsg15_01,
    spcMsg15_01,
    spcMsg15_01,
    spcMsg15_01,
    spcMsg15_01,
    spcMsg15_01,
    spcMsg15_01,
    spcMsg15_01,
    spcMsg15_01,
    spcMsg15_01,
    spcMsg15_01,
    spcMsg15_01,
    spcMsg15_01,
    spcMsg15_01,
};

ccEvMsgData spcMsg16_01[2] = {
    { 0x100, 0, "Ha ha ha :)\0This is so exciting! ;D\0\0" },
    { 0, 0, "What now?\0You want to trade?\0\0" },
};

ccEvMsgData* spcMsg16[16] = {
    spcMsg16_01,
    spcMsg16_01,
    spcMsg16_01,
    spcMsg16_01,
    spcMsg16_01,
    spcMsg16_01,
    spcMsg16_01,
    spcMsg16_01,
    spcMsg16_01,
    spcMsg16_01,
    spcMsg16_01,
    spcMsg16_01,
    spcMsg16_01,
    spcMsg16_01,
    spcMsg16_01,
    spcMsg16_01,
};

ccEvMsgData spcMsg17_01[2] = {
    { 0x100, 0, "Can I help you?\0\0\0" },
    { 0, 0, "This is a nice change of pace.\0\0\0" },
};

ccEvMsgData* spcMsg17[16] = {
    spcMsg17_01,
    spcMsg17_01,
    spcMsg17_01,
    spcMsg17_01,
    spcMsg17_01,
    spcMsg17_01,
    spcMsg17_01,
    spcMsg17_01,
    spcMsg17_01,
    spcMsg17_01,
    spcMsg17_01,
    spcMsg17_01,
    spcMsg17_01,
    spcMsg17_01,
    spcMsg17_01,
    spcMsg17_01,
};

ccEvMsgData** spcMsgTbl[18] = {
    0,
    spcMsg1,
    spcMsg2,
    spcMsg3,
    spcMsg4,
    spcMsg5,
    spcMsg6,
    spcMsg7,
    spcMsg8,
    spcMsg9,
    spcMsg10,
    spcMsg11,
    spcMsg12,
    spcMsg13,
    spcMsg14,
    spcMsg15,
    spcMsg16,
    spcMsg17,
};

ccEvMsgData spcMsgPartyIn10_1 = { 0x100, 0, "Right, let's go.\0\0\0" };

ccEvMsgData spcMsgPartyIn10_2 = { 0x100, 0, "Yo!\0Hang on, I'll be right there!\0\0" };

ccEvMsgData spcMsgPartyIn10_3 = { 0x100, 0, "Oh all right... \0Keep your pants on!\0\0" };

ccEvMsgData spcMsgPartyIn10_4 = { 0x100, 0, "Oh, it's you.\0Wait just a minute.\0\0" };

ccEvMsgData spcMsgPartyIn10_5 = { 0x100, 0, "You want to play with me, huh?\0Great! I'll be right there!\0\0" };

ccEvMsgData spcMsgPartyIn10_6 = { 0x100, 0, "Leave it to me.\0\0\0" };

ccEvMsgData spcMsgPartyIn10_7 = { 0x100, 0, "...I'm coming.\0\0\0" };

ccEvMsgData spcMsgPartyIn10_8 = { 0x100, 0, "Hark! He of fair eyes!\0Let us join in an adventure!\0\0" };

ccEvMsgData spcMsgPartyIn10_9 = { 0x100, 0, "Why hello there.\0Give me just a moment.\0I'll be right there.\0" };

ccEvMsgData spcMsgPartyIn10_10 = { 0x100, 0, "Um... okay.\0\0\0" };

ccEvMsgData spcMsgPartyIn10_11 = { 0x100, 0, "Thank you for choosing me!\0I will do my best!\0\0" };

ccEvMsgData spcMsgPartyIn10_12 = { 0x100, 0, "Thanks for inviting me.\0Today I'll make a fortune!\0\0" };

ccEvMsgData spcMsgPartyIn10_13 = { 0x100, 0, "It's you.\0...I'm on my way.\0\0" };

ccEvMsgData spcMsgPartyIn10_14 = { 0x100, 0, "Thank you so very much for\0inviting me today.\0\0" };

ccEvMsgData spcMsgPartyIn10_15 = { 0x100, 0, "OK, here I come!\0\0\0" };

ccEvMsgData spcMsgPartyIn10_16 = { 0x100, 0, "All righty, I'm coming!\0\0\0" };

ccEvMsgData spcMsgPartyIn10_17 = { 0x100, 0, "Let's have some fun.\0\0\0" };

ccEvMsgData* spcMsgPartyIn10[18] = {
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
};

ccEvMsgData spcMsgPartyIn11_1 = { 0x100, 0, "Light, rhet Z goh.\0\0\0" };

ccEvMsgData* spcMsgPartyIn11[18] = {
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
};

ccEvMsgData spcMsgPartyIn20_1 = { 0x100, 0, "Oh?\0Changed your mind?\0\0" };

ccEvMsgData spcMsgPartyIn20_2 = { 0x100, 0, "I knew it, I knew it.\0You're lost without me, right?\0\0" };

ccEvMsgData spcMsgPartyIn20_3 = { 0x100, 0, "Hey, make up your damn mind,\0will ya?\0\0" };

ccEvMsgData spcMsgPartyIn20_4 = { 0x100, 0, "What?\0Need me after all?\0\0" };

ccEvMsgData spcMsgPartyIn20_5 = { 0x100, 0, "Yeah, yeah!\0I'm game any time!\0\0" };

ccEvMsgData spcMsgPartyIn20_6 = { 0x100, 0, "Have you changed your mind?\0Well... I will not object.\0\0" };

ccEvMsgData spcMsgPartyIn20_7 = { 0x100, 0, "...Again?\0\0\0" };

ccEvMsgData spcMsgPartyIn20_8 = { 0x100, 0, "So, you need me after all!\0Yes, of course!\0\0" };

ccEvMsgData spcMsgPartyIn20_9 = { 0x100, 0, "Change in plans?\0Be sure about your decisions.\0\0" };

ccEvMsgData spcMsgPartyIn20_10 = { 0x100, 0, "Oh? We're going again?\0Well, I don't mind...\0\0" };

ccEvMsgData spcMsgPartyIn20_11 = { 0x100, 0, "Yes! I understand!\0Let's do our best!\0\0" };

ccEvMsgData spcMsgPartyIn20_12 = { 0x100, 0, "Huh? Going again?\0Fine by me.\0\0" };

ccEvMsgData spcMsgPartyIn20_13 = { 0x100, 0, "We're going again?\0...All right.\0\0" };

ccEvMsgData spcMsgPartyIn20_14 = { 0x100, 0, "Once again then?\0It would be my pleasure.\0\0" };

ccEvMsgData spcMsgPartyIn20_15 = { 0x100, 0, "What?\0Scared to go without me, huh?\0\0" };

ccEvMsgData spcMsgPartyIn20_16 = { 0x100, 0, "Hm? Another adventure?\0Oh good. I wanted to play more.\0\0" };

ccEvMsgData spcMsgPartyIn20_17 = { 0x100, 0, "Oh?\0You still need me?\0\0" };

ccEvMsgData* spcMsgPartyIn20[18] = {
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
};

ccEvMsgData spcMsgPartyIn21_1 = { 0x100, 0, "O?\0Chain ged Ure maind?\0" "0" };

ccEvMsgData* spcMsgPartyIn21[18] = {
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
};

ccEvMsgData spcMsgPartyOut10_1 = { 0x100, 0, "Today's been fun.\0Until next time... perhaps.\0\0" };

ccEvMsgData spcMsgPartyOut10_2 = { 0x100, 0, "Later!\0Don't be late for school!\0\0" };

ccEvMsgData spcMsgPartyOut10_3 = { 0x100, 0, "Later!\0Maybe I'll go with you again\0sometime.\0" };

ccEvMsgData spcMsgPartyOut10_4 = { 0x100, 0, "Thanks for everything.\0See ya soon!\0\0" };

ccEvMsgData spcMsgPartyOut10_5 = { 0x100, 0, "See ya!\0Let's do this again!\0\0" };

ccEvMsgData spcMsgPartyOut10_6 = { 0x100, 0, "Call me again if you need my help.\0Farewell!\0\0" };

ccEvMsgData spcMsgPartyOut10_7 = { 0x100, 0, "...Farewell.\0\0\0" };

ccEvMsgData spcMsgPartyOut10_8 = { 0x100, 0, "A splendid adventure!\0Farewell, he of fair eyes!\0\0" };

ccEvMsgData spcMsgPartyOut10_9 = { 0x100, 0, "Quite a worthwhile adventure.\0Do invite me again.\0\0" };

ccEvMsgData spcMsgPartyOut10_10 = { 0x100, 0, "Thanks for today.\0Okay then, bye...\0\0" };

ccEvMsgData spcMsgPartyOut10_11 = { 0x100, 0, "Thank you very much!\0Please invite me again!\0\0" };

ccEvMsgData spcMsgPartyOut10_12 = { 0x100, 0, "Hmm, didn't make much money...\0Next time let's get rich!\0\0" };

ccEvMsgData spcMsgPartyOut10_13 = { 0x100, 0, "Hmph! Right then. Farewell.\0\0\0" };

ccEvMsgData spcMsgPartyOut10_14 = { 0x100, 0, "Thank you for today.\0Take care.\0\0" };

ccEvMsgData spcMsgPartyOut10_15 = { 0x100, 0, "So long!\0Call me ASAP when you go again!\0\0" };

ccEvMsgData spcMsgPartyOut10_16 = { 0x100, 0, "Bye now. :)\0Today was lots of fun.\0\0" };

ccEvMsgData spcMsgPartyOut10_17 = { 0x100, 0, "Well, see you soon.\0\0\0" };

ccEvMsgData* spcMsgPartyOut10[18] = {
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
};

ccEvMsgData spcMsgPartyOut11_1 = { 0x100, 0, "2 dates bee nn phun.\0An till next thyme... perhaps.\0\0" };

ccEvMsgData* spcMsgPartyOut11[18] = {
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
};

ccEvMsgData spcMsgPresent10_1[5] = {
    { 0x100, 0, "Hmmm...\0So, what is this thing?\0\0" },
    { 0x100, 0, "Thanks!\0I'll gladly accept this.\0\0" },
    { 0x100, 0, "Thanks!\0You sure are a nice person.\0\0" },
    { 0x100, 0, "It's as if you know just what\0I need.\0\0" },
    { 0x100, 0, "Thank you...\0I feel sort of embarassed\0thanking you like this.\0" },
};

ccEvMsgData spcMsgPresent10_2[5] = {
    { 0x100, 0, "Well...\0Sure, I'll take it.\0\0" },
    { 0x100, 0, "Dude thanks!\0I'll take it!\0\0" },
    { 0x100, 0, "Pretty generous of you.\0This is a really cool item.\0Thanks!\0" },
    { 0x100, 0, "Wow, what luck!\0Just what I needed man.\0\0" },
    { 0x100, 0, "You sure I can have this?\0Damn! Thanks man!\0\0" },
};

ccEvMsgData spcMsgPresent10_3[5] = {
    { 0x100, 0, "Yeah, right.\0What am I supposed to do\0with this?!\0" },
    { 0x100, 0, "If you're givin' it away, \0I'll take it.\0\0" },
    { 0x100, 0, "Really...\0You're a hell of a guy.\0\0" },
    { 0x100, 0, "You damn fool!\0There's no way I could repay you\0for this.\0" },
    { 0x100, 0, "Damn...\0I guess I gotta say it...\0Th - thanks...\0" },
};

ccEvMsgData spcMsgPresent10_4[5] = {
    { 0x100, 0, "I guess I'll take it...\0It's a piece of junk though...\0\0" },
    { 0x100, 0, "Hey, thanks!\0\0\0" },
    { 0x100, 0, "Thanks.\0I'll make use of it.\0\0" },
    { 0x100, 0, "Whoa, now this I can use.\0Thanks!\0\0" },
    { 0x100, 0, "I wish I could show my gratitude\0a bit better...\0Thanks a lot.\0" },
};

ccEvMsgData spcMsgPresent10_5[5] = {
    { 0x100, 0, "Hey, wait a sec!\0What am I gonna used this for?\0\0" },
    { 0x100, 0, "OK!\0I'll take it!\0\0" },
    { 0x100, 0, "Hey thanks.\0These come in pretty handy.\0\0" },
    { 0x100, 0, "Awesome!\0This isn't cheap you know!\0Thanks a lot!\0" },
    { 0x100, 0, "Oooooh! Awesome!\0I totally wanted this!\0I'll... repay you later!\0" },
};

ccEvMsgData spcMsgPresent10_6[5] = {
    { 0x100, 0, "...All right.\0I'll take it.\0\0" },
    { 0x100, 0, "Hm, thank you.\0\0\0" },
    { 0x100, 0, "Thank you!\0I will accept this.\0\0" },
    { 0x100, 0, "Thank you for such a rare item.\0I will use it with great care.\0\0" },
    { 0x100, 0, "An expensive item like this?!\0Thank you. I will accept this as\0a symbol of our friendship.\0" },
};

ccEvMsgData spcMsgPresent10_7[5] = {
    { 0x100, 0, "...hmm\0\0\0" },
    { 0x100, 0, "...Thank you.\0\0\0" },
    { 0x100, 0, "...My thanks to you.\0\0\0" },
    { 0x100, 0, "...My thanks.\0I'm very grateful.\0\0" },
    { 0x100, 0, "Thank you...\0I'll never forget this day.\0\0" },
};

ccEvMsgData spcMsgPresent10_8[5] = {
    { 0x100, 0, "...I may find a use for this item\0one day...\0\0" },
    { 0x100, 0, "Oh, thank you, he of fair eyes!\0\0\0" },
    { 0x100, 0, "My thanks, he of fair eyes!\0Your kindness touches me!\0\0" },
    { 0x100, 0, "How splendid!\0My thanks to you. You are the\0greatest of friends!!\0" },
    { 0x100, 0, "Woah, such a delicious item!\0You are certainly the ultimate\0friend!!\0" },
};

ccEvMsgData spcMsgPresent10_9[5] = {
    { 0x100, 0, "Understood.\0I'll take this for now.\0\0" },
    { 0x100, 0, "Thank you.\0I'm sure it will prove useful.\0\0" },
    { 0x100, 0, "Not a bad item.\0I'll make effective use of it.\0\0" },
    { 0x100, 0, "Quite an item here!\0I can only be in admiration\0of your generosity.\0" },
    { 0x100, 0, "This is... an incredible item!\0Thank you! I will definitely\0repay you.\0" },
};

ccEvMsgData spcMsgPresent10_10[5] = {
    { 0x100, 0, "I... uh... um...\0Thanks.\0\0" },
    { 0x100, 0, "Uh... you mean I can have this?\0...Thank you.\0\0" },
    { 0x100, 0, "I can really have this for\0free?\0...Thank you very much.\0" },
    { 0x100, 0, "Oh wow!\0Such a fine item...\0Thank you so very much.\0" },
    { 0x100, 0, "Thank you... I'm so happy.\0I... I don't usually get presents\0from people.\0" },
};

ccEvMsgData spcMsgPresent10_11[5] = {
    { 0x100, 0, "Oh, thank you very much.\0\0\0" },
    { 0x100, 0, "Thank you very much!\0I'll do my best!\0\0" },
    { 0x100, 0, "How thoughtful of you!\0Thank you very much!\0\0" },
    { 0x100, 0, "Such a precious item...\0I can really have this?\0Thank you so very much.\0" },
    { 0x100, 0, "What a wonderful item!\0Thank you very much!\0I'll cherish it forever!\0" },
};

ccEvMsgData spcMsgPresent10_12[5] = {
    { 0x100, 0, "Hmm?\0If you're offering, I'll take it.\0\0" },
    { 0x100, 0, "Oh thanks.\0I'll take it.\0\0" },
    { 0x100, 0, "Good timing!\0I was just looking for one\0of these.\0" },
    { 0x100, 0, "Gee thanks.\0You sure it's okay to take\0such a nice item?\0" },
    { 0x100, 0, "Oh wow!\0Really gorgeous item here!\0Thanks a million!\0" },
};

ccEvMsgData spcMsgPresent10_13[5] = {
    { 0x100, 0, "Hmph! I'll take it.\0\0\0" },
    { 0x100, 0, "Got it!\0I'll make use of it!\0\0" },
    { 0x100, 0, "Pretty good item.\0Should come in handy.\0\0" },
    { 0x100, 0, "An expensive item.\0My thanks.\0\0" },
    { 0x100, 0, "Hm, a marvelous item!\0I accept your sincerity along\0with this gift.\0" },
};

ccEvMsgData spcMsgPresent10_14[5] = {
    { 0x100, 0, "Thank you very much.\0\0\0" },
    { 0x100, 0, "Thank you very much.\0I'll treasure this always.\0\0" },
    { 0x100, 0, "Thank you very much.\0I'm very happy!\0\0" },
    { 0x100, 0, "A wonderful gift.\0Thank you very much.\0I will cherish it!\0" },
    { 0x100, 0, "Such a wonderful gift!\0Thank you so very much.\0You've made me so happy!\0" },
};

ccEvMsgData spcMsgPresent10_15[5] = {
    { 0x100, 0, "Huh?\0What item is this?\0\0" },
    { 0x100, 0, "Yeah, I'll take it.\0Thanks.\0\0" },
    { 0x100, 0, "Hey, you read my mind.\0This is just what I wanted.\0\0" },
    { 0x100, 0, "Wow, how nice of you.\0I'm keeping this one.\0\0" },
    { 0x100, 0, "You sure I can really have this?\0I, uh... um...\0...Thank you.\0" },
};

ccEvMsgData spcMsgPresent10_16[5] = {
    { 0x100, 0, "Hmmm... :/\0I'm not sure what it is,\0but I'll take it I guess.\0" },
    { 0x100, 0, "Thanks!\0I'll take it. :)\0\0" },
    { 0x100, 0, "Oh, wow!\0Thanks!\0Heh heh, lucky for me ;)\0" },
    { 0x100, 0, "Oh boy! :D\0I totally wanted this one.\0Thanks a lot!\0" },
    { 0x100, 0, "No way! You're giving me this?\0Yaaaaay! :*\0One more for the collection!\0" },
};

ccEvMsgData spcMsgPresent10_17[5] = {
    { 0x100, 0, "You may want to be a bit more\0considerate, when giving a gift.\0\0" },
    { 0x100, 0, "Such a cute gift.\0\0\0" },
    { 0x100, 0, "Thank you.\0I'll accept this.\0\0" },
    { 0x100, 0, "My!\0Such an expensive item.\0Why, thank you.\0" },
    { 0x100, 0, "Are you expecting something in\0return for this precious item?\0I wonder...\0" },
};

ccEvMsgData* spcMsgPresent10[18] = {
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
};

ccEvMsgData spcMsgPresent11_1[5] = {
    { 0x100, 0, "Phew mmm...\0Sow at z this thin Gg?\0\0" },
    { 0x100, 0, "Tanks!\0Eye ru glad lia except this.\0\0" },
    { 0x100, 0, "Tanks!\0U sure are ah nai su per son.\0\0" },
    { 0x100, 0, "Itza eff U now just watt\0eye knead.\0\0" },
    { 0x100, 0, "Tank U...\0Eye field thor tzoff em bra sedd\0tank ink u like this.\0" },
};

ccEvMsgData* spcMsgPresent11[18] = {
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
};

ccEvMsgData inuMsg0[8] = {
    { 0x100, 0, "My name's Johnny, the stray\0Grunty.\0\0" },
    { 0x1, 0, "I'll die if I stop.\0\0\0" },
    { 0, 0, "Stop talking to me!\0\0\0" },
    { 0x1, 0, "I've never seen you around here\0before.\0\0" },
    { 0, 0, "Who... are you?\0\0\0" },
    { 0x1, 0, "Have you ever heard of\0Rocker Grunty?\0\0" },
    { 0x1, 0, "He was the fastest of our tribe.\0\0\0" },
    { 0, 0, "If you run into him, tell him\0I said \"hi.\"\0\0" },
};

ccEvMsgData inuMsg1[7] = {
    { 0x100, 0, "Th' name's Sal, the stray Grunty,\0don'tcha know.\0\0" },
    { 0x1, 0, "Are ya raisin' young'uns in\0th'stable out yonder?\0\0" },
    { 0, 0, "Them's be mine, don't ya know.\0Ya'd better raise 'em good!\0\0" },
    { 0x1, 0, "Th' air in this town ber pure,\0n' clean.\0\0" },
    { 0, 0, "Wouldn'tcha say?\0\0\0" },
    { 0x1, 0, "Ya heard'a Iron Grunty ain't ya?\0\0\0" },
    { 0, 0, "S'all right if'n ya don't.\0Gahead n' ferget it.\0\0" },
};

ccEvMsgData inuMsg2[7] = {
    { 0x100, 0, "Like, my name is Lottel,\0the stray Grunty?\0\0" },
    { 0x1, 0, "I like, enjoy wandering around\0here?\0\0" },
    { 0, 0, "So like, leave me alone okay?\0\0\0" },
    { 0x1, 0, "It's like, people here can't\0seem to relax?\0\0" },
    { 0, 0, "They should like, walk slower,\0don't you think?\0\0" },
    { 0x1, 0, "Like, have you ever heard of\0Bony Grunty?\0\0" },
    { 0, 0, "Really? Then like, whatever.\0\0\0" },
};

ccEvMsgData inuMsg3[7] = {
    { 0x100, 0, "My name is Suzie, the stray Grunty.\0\0\0" },
    { 0x1, 0, "I just love this town.\0Why you ask?\0\0" },
    { 0, 0, "Heh heh heh..\0That's none of your business.\0\0" },
    { 0x1, 0, "Do you mind?\0Just what are you staring at?\0\0" },
    { 0, 0, "You can stare all you like,\0But I won't trade with you.\0\0" },
    { 0x1, 0, "Do you know Aqua Grunty?\0\0\0" },
    { 0, 0, "No, you say?\0Well then, never mind.\0\0" },
};

ccEvMsgData chibiMsg[35] = {
    { 0x100, 0, "Daddy! I'm hungry oink!\0\0\0" },
    { 0, 0, "I'm so hungry I'll eat anything!\0\0\0" },
    { 0, 0, "I'm hungry oink!\0Gimme something to eat, oink!\0\0" },
    { 0x1, 0, "I wanna eat something minty,\0oink!\0\0" },
    { 0, 0, "They grow by a really hot\0square face oink!\0\0" },
    { 0x1, 0, "I wanna eat something\0raw and spicy, oink!\0\0" },
    { 0, 0, "They grow by a really old weird\0weapon, oink!\0\0" },
    { 0x1, 0, "I wanna eat something juicy, oink!\0\0\0" },
    { 0, 0, "They grow by some ribs that\0used to be an ocean, oink!\0\0" },
    { 0x1, 0, "I wanna eat something really\0sweet and round, oink!\0\0" },
    { 0, 0, "They grow by a barnacle,\0oink!\0\0" },
    { 0x1, 0, "I wanna eat something cold\0and spicy, oink!\0\0" },
    { 0, 0, "They grow by a big Buddha\0statue, oink!\0\0" },
    { 0x1, 0, "I wanna eat something cold and\0really sweet, oink!\0\0" },
    { 0, 0, "They grow by a really cold\0pillar, oink!\0\0" },
    { 0x1, 0, "I wanna eat something white\0and spicy, oink!\0\0" },
    { 0, 0, "They grow by a wall at the end\0of a maze, oink!\0\0" },
    { 0x1, 0, "I wanna eat something really\0sweet, oink!\0\0" },
    { 0, 0, "They grow by a big cocoon, oink!\0\0\0" },
    { 0x1, 0, "I wanna eat something that\0makes me big, oink!\0\0" },
    { 0, 0, "They grow in a mushroom\0boulder's shadow, oink!\0\0" },
    { 0x1, 0, "I wanna eat something noisy,\0oink!\0\0" },
    { 0, 0, "They grow by a pointy tower,\0oink!\0\0" },
    { 0x1, 0, "I wanna eat something crispy\0and sweet, oink!\0\0" },
    { 0, 0, "They grow deep in the green\0forest, oink!\0\0" },
    { 0x1, 0, "I wanna eat something really\0bitter, oink!\0\0" },
    { 0, 0, "They grow deep in a really\0dark labyrinth, oink!\0\0" },
    { 0x1, 0, "I wanna eat something really\0sour, oink!\0\0" },
    { 0, 0, "They grow deep in a really\0fancy gallery, oink!\0\0" },
    { 0x1, 0, "I wanna eat something really\0salty, oink!\0\0" },
    { 0, 0, "They grow in a really deep\0cave, oink!\0\0" },
    { 0x1, 0, "I wanna eat something that\0tastes like blood, oink!\0\0" },
    { 0, 0, "They grow in the stomach of\0a really scary monster, oink!\0\0" },
    { 0x1, 0, "I wanna eat something really\0expensive, oink!\0\0" },
    { 0, 0, "Some of them grow inside of an\0important story, oink!\0\0" },
};

ccEvMsgData chibiMsgB[35] = {
    { 0x100, 0, "Father! I'm hungry, oink!\0\0\0" },
    { 0, 0, "I'm so hungry, I'd eat anything!\0\0\0" },
    { 0, 0, "I'm hungry, oink!\0Feed me something to eat,\0oink!\0" },
    { 0x1, 0, "I wanna eat some Grunt Mints,\0oink!\0\0" },
    { 0, 0, "They grow near a very hot\0square face, oink!\0\0" },
    { 0x1, 0, "I wanna eat Twilight Onions, oink!\0\0\0" },
    { 0, 0, "They grow near a very old,\0strange weapon, oink!\0\0" },
    { 0x1, 0, "I wanna eat Snaky Cactus,\0oink!\0\0" },
    { 0, 0, "They grow near some ribs that\0were once an ocean, oink!\0\0" },
    { 0x1, 0, "I wanna eat Oh No Melon, oink!\0\0\0" },
    { 0, 0, "They grow near barnacles, oink!\0\0\0" },
    { 0x1, 0, "I wanna eat Cordyceps, oink!\0\0\0" },
    { 0, 0, "They grow near a large statue\0of Buddha, oink!\0\0" },
    { 0x1, 0, "I wanna eat White Cherries, oink!\0\0\0" },
    { 0, 0, "They grow near a very cold\0pillar, oink!\0\0" },
    { 0x1, 0, "I wanna eat Root Vegetables,\0oink!\0\0" },
    { 0, 0, "They grow near a wall at the\0end of the labyrinth, oink!\0\0" },
    { 0x1, 0, "I wanna eat La Pumpkins, oink!\0\0\0" },
    { 0, 0, "They grow near huge cocoons,\0oink!\0\0" },
    { 0x1, 0, "I wanna eat Mushrooms, oink!\0\0\0" },
    { 0, 0, "They grow in the shadow of\0mushroom boulders, oink!\0\0" },
    { 0x1, 0, "I wanna eat Mandragoras, oink!\0\0\0" },
    { 0, 0, "They grow near pointed towers,\0oink!\0\0" },
    { 0x1, 0, "I wanna eat Piney Apples, oink!\0\0\0" },
    { 0, 0, "They grow deep in the green\0forests, oink!\0\0" },
    { 0x1, 0, "I wanna eat Immature Eggs, oink!\0\0\0" },
    { 0, 0, "They grow deep in a very dark\0labyrinth, oink!\0\0" },
    { 0x1, 0, "I wanna eat Bear Cat Eggs,\0oink!\0\0" },
    { 0, 0, "They grow deep in a very fancy\0gallery, oink!\0\0" },
    { 0x1, 0, "I wanna eat Invisible Eggs,\0oink!\0\0" },
    { 0, 0, "They grow inside a very deep\0cave, oink!\0\0" },
    { 0x1, 0, "I wanna eat Bloody Eggs, oink!\0\0\0" },
    { 0, 0, "They grow in the stomach of a\0very scary monster, oink!\0\0" },
    { 0x1, 0, "I wanna eat Golden Eggs, oink!\0\0\0" },
    { 0, 0, "Just a few grow inside of an\0important story, oink!\0\0" },
};

ccEvMsgData pgEvoMsg[2] = {
    { 0x100, 0, "...!?\0There is something going on!\0\0" },
    { 0x100, 0, "Something is changing within\0its body.\0It is now turning into an adult!\0" },
};

ccEvMsgData kusoKizokuMsg[16] = {
    { 0x100, 0, "Oh, mon ami?\0Do you need me?\0\0" },
    { 0x1, 0, "Oh, mon ami! Thank you!\0I've become a fine gentleman,\0because of you.\0" },
    { 0x1, 0, "To thank you for all your loving\0care, I want you to have this,\0mon ami!\0" },
    { 0x1, 0, "Use this in the field to call\0me, mon ami!\0\0" },
    { 0, 0, "I'll repay my debt to you,\0mon ami!\0\0" },
    { 0x1, 0, "Although I am now a gentleman...\0There is no need for two Noble\0Grunties in this town.\0" },
    { 0, 0, "Adieu!\0Thank you, mon ami!\0\0" },
    { 0x1, 0, "Oh, mon ami!\0Would you like to trade for my\0treasure?\0" },
    { 0, 0, "If you adore me, of course you'll\0give me something great, oui?\0\0" },
    { 0, 0, "Mon ami! Mon ami!\0Hahaha!!!\0\0" },
    { 0x1, 0, "...Forgive me.\0\0\0" },
    { 0, 0, "...I was thinking of Felzen...\0Anyway, who are you?\0\0" },
    { 0x1, 0, "Compared to Marie Antionette,\0you're nothing. You'll be serving\0her for all eternity.\0" },
    { 0, 0, "And me as well! AHAHAHAHAHA!\0\0\0" },
    { 0x1, 0, "Oh, mon ami! Thank you so much!\0Because of you, I've become a\0fine gentleman.\0" },
    { 0, 0, "I must repay my debt to you,\0mon ami!\0\0" },
};

ccEvMsgData kusoIronMsg[13] = {
    { 0x100, 0, "Master?\0How may I serve you, clang!\0\0" },
    { 0x1, 0, "Oh master! Thank you so much!\0Thanks to you, I'm fully\0grown, clang!\0" },
    { 0x1, 0, "To repay all your loving care,\0please accept this, clang!\0\0" },
    { 0x1, 0, "Use that in the field to call\0me, clang!\0\0" },
    { 0, 0, "I must repay my debt to you,\0clang!\0\0" },
    { 0x1, 0, "Although I'm now fully grown,\0there is no need for two Iron\0Grunties in this town, clang!\0" },
    { 0, 0, "I thank you clang!\0Farewell, clang!\0\0" },
    { 0, 0, "Master...\0I've missed you clang!\0Shall we trade, clang?\0" },
    { 0, 0, "Someday...\0I want to run about the field\0with you again, clang!\0" },
    { 0, 0, "My master...\0My back is not a beetle, clang!\0\0" },
    { 0, 0, "Oh master...\0The armor I wear is from my\0previous master, clang!\0" },
    { 0x1, 0, "Oh master! Thank you so much!\0Thanks to you, I'm fully\0grown, clang!\0" },
    { 0, 0, "I must repay my debt to you,\0clang!\0\0" },
};

ccEvMsgData poisonGusoMsg[15] = {
    { 0x100, 0, "Master?\0What is it, ribbit?\0\0" },
    { 0x1, 0, "Oh master! Thank you ribbit!\0Thanks to you, I've become an\0adult, ribbit!\0" },
    { 0x1, 0, "To thank you for raising me,\0please take this, ribbit!\0\0" },
    { 0x1, 0, "I want you to use that in the\0field to call me, ribbit!\0\0" },
    { 0, 0, "I must repay my debt to you,\0ribbit!\0\0" },
    { 0, 0, "Although I've become an adult,\0there is no need for two Poison\0Grunties in this town, ribbit!\0" },
    { 0, 0, "Goodbye, ribbit!\0Thank you, ribbit!\0\0" },
    { 0, 0, "Master?\0You're extra red today,ribbit!\0Shall we trade, ribbit?\0" },
    { 0x1, 0, "I'm all alone, ribbit...\0No one will be my friend,\0ribbit.\0" },
    { 0, 0, "How am I different from\0everyone else, ribbit?\0\0" },
    { 0x1, 0, "In spite of myself, I can see\0many many things, ribbit!\0\0" },
    { 0, 0, "I'm always watching you, \0master, ribbit!\0\0" },
    { 0, 0, "I want you to speak to me\0more, ribbit... Master,\0do you dislike me, ribbit?\0" },
    { 0x1, 0, "Ohh, master! Thank you, ribbit!\0Thanks to you, I'm now an\0adult, ribbit!\0" },
    { 0, 0, "I must repay my debt to you,\0ribbit!\0\0" },
};

ccEvMsgData kusoBoneMsg[17] = {
    { 0x100, 0, "Master? What is it, rattle!?\0\0\0" },
    { 0x1, 0, "Master! Thank you, rattle!\0Thanks to you, I've grown up,\0rattle!\0" },
    { 0x1, 0, "To thank you for raising me,\0I give you this, rattle!\0\0" },
    { 0x1, 0, "Use that in the field to call\0me, rattle!\0\0" },
    { 0, 0, "I must repay my debt to you,\0rattle!\0\0" },
    { 0x1, 0, "Although I'm grown up now, rattle.\0There's no need for two Boney\0Grunties in this town, rattle.\0" },
    { 0, 0, "Goodbye, rattle.\0Thank you, rattle.\0\0" },
    { 0, 0, "I'll trade you a rich and smooth\0item for a thick yummy one,\0rattle!\0" },
    { 0, 0, "My bony body is filled with\0dreams, rattle!\0Rattle?\0" },
    { 0, 0, "Even if only my bones remain,\0they will come true, rattle!\0rattle?\0" },
    { 0, 0, "No matter what, I'll always have\0my bones, rattle!\0\0" },
    { 0, 0, "Master! Thank you, rattle!\0Thanks to you, I've grown up,\0rattle!\0" },
    { 0, 0, "I must repay my debt to you,\0rattle!\0\0" },
    { 0, 0, "Shall we trade, rattle?\0\0\0" },
    { 0, 0, "Is that all right, rattle?\0OK, rattle!\0\0" },
    { 0, 0, "You want to trade again, rattle?\0\0\0" },
    { 0, 0, "Let's trade again sometime,\0rattle!\0\0" },
};

ccEvMsgData suneGusoMsg[18] = {
    { 0x100, 0, "Chief?\0What is it, hisss!\0\0" },
    { 0x1, 0, "Chief! Thank you, hisss!\0Thanks to you, I'm full grown,\0hisss!\0" },
    { 0, 0, "To thank you for raising me,\0I give you this, hisss!\0\0" },
    { 0, 0, "Use that in the field to call\0me, hisss!\0\0" },
    { 0, 0, "I do very good work for you,\0hisss!\0\0" },
    { 0x1, 0, "Although I'm fully grown, there\0isn't a need for two Snakey\0Grunties in this town, hisss!\0" },
    { 0, 0, "Goodbye, hisss!\0Thank you, hisss!\0\0" },
    { 0, 0, "Let's trade my nice goods for\0Chief's nice goods, hisss!\0\0" },
    { 0, 0, "I am...\0A little devil, hisss!\0\0" },
    { 0, 0, "Where to?\0We should go together, hisss!\0\0" },
    { 0x1, 0, "Hisss...\0\0\0" },
    { 0, 0, "Too noisy, hisss?\0This is the only way that\0I talk, hisss!\0" },
    { 0x1, 0, "Chief!! Thank you, hisss!\0Thanks to you, I'm full grown,\0hisss!\0" },
    { 0, 0, "I do good work for you, hisss!\0\0\0" },
    { 0, 0, "Would you like to trade,\0hisss?\0\0" },
    { 0, 0, "Is that okay, hisss?\0OK hisss!\0\0" },
    { 0, 0, "Want to trade again, hisss?\0\0\0" },
    { 0, 0, "See you again, hisss!\0\0\0" },
};

ccEvMsgData kusoAquaMsg[19] = {
    { 0, 0, "Red King?\0You need something, glubglub?\0\0" },
    { 0x1, 0, "Red King, thank you, glubglub!\0Thanks to you, I've matured,\0glubglub!\0" },
    { 0x1, 0, "To thank you for raising me,\0I want you to have this,\0glubglub!\0" },
    { 0x1, 0, "Use that in the field to call me,\0glubglub!\0\0" },
    { 0, 0, "I must repay my debt to you,\0glubglub!\0\0" },
    { 0x1, 0, "Although I'm now mature, this\0town just doesn't need two Aqua\0Grunties, glubglub!\0" },
    { 0, 0, "Goodbye, glubglub!\0Thank you, glubglub!\0\0" },
    { 0, 0, "Let's trade Red King's item\0for this item floating in\0the sea, glubglub!\0" },
    { 0, 0, "My heart is so pure,\0like my body, glubglub...\0\0" },
    { 0, 0, "My life will not be like foam\0drifting by, I will live\0fiercely, glubglub!\0" },
    { 0x1, 0, "Waves... I push and then pull...\0pull and then push...\0glubglub...\0" },
    { 0x1, 0, "...is not what I do.\0\0\0" },
    { 0, 0, "I will go when I go, glubglub!\0\0\0" },
    { 0x1, 0, "Red King, thank you, glubglub!\0Thanks to you, I've matured,\0glubglub!\0" },
    { 0, 0, "I must repay my debt to you,\0glubglub!\0\0" },
    { 0, 0, "What do you want to trade?\0glubglub?\0\0" },
    { 0, 0, "Is that OK, glubglub?\0OK, glubglub!\0\0" },
    { 0, 0, "Want to trade more, glubglub?\0\0\0" },
    { 0, 0, "Let's do this again, glubglub!\0\0\0" },
};

ccEvMsgData kusoMilkMsg[17] = {
    { 0x100, 0, "Oh my, what is it, darling\x81\x9A?\0\0\0" },
    { 0x1, 0, "Oh darling! Thank you\x81\x9A!\0Thanks to you, I'm all grown\0up now\x81\x9A!\0" },
    { 0x1, 0, "Oh my, now I can respond to\0darling's luv\x81\x9A!\0Take this\x81\x9A!\0" },
    { 0x1, 0, "Oh my, use that in the field to\0call me\x81\x9A!\0\0" },
    { 0, 0, "Oh my, I'll repay my debt and\0then some\x81\x9A!\0\0" },
    { 0x1, 0, "Although I'm all grown up now...\0There's no room for two Milky\0Grunties! Thank you\x81\x9A.\0" },
    { 0, 0, "But this isn't goodbye\x81\x9A.\0\0\0" },
    { 0, 0, "Oh my, would you like to trade,\0darling\x81\x9A?\0\0" },
    { 0, 0, "Darling, I love you!!\0Hee hee hee hee...\x81\x9A\0\0" },
    { 0, 0, "Darling, if you cheat on me, I'll\0hit you with the super-ultra\0mega-atomic smash! Got it\x81\x9A?!\0" },
    { 0, 0, "Darling, take me out, won't you\x81\x9A?\0Oh my, why I'd go anywhere if\0it's with you, darling\x81\x9A.\0" },
    { 0x1, 0, "Thank you, darling\x81\x9A!\0Thanks to you, I'm all grown up\x81\x9A!\0\0" },
    { 0, 0, "Oh my, I'll repay my debt and\0then some\x81\x9A!\0\0" },
    { 0, 0, "Oh my, what shall we trade\x81\x9A?\0\0\0" },
    { 0, 0, "Is this OK\x81\x9A?\0OK\x81\x9A\x81I\0\0" },
    { 0, 0, "Oh my, want to trade again\x81\x9A?\0\0\0" },
    { 0, 0, "Oh my, next time\x81\x9A!\0\0\0" },
};

ccEvMsgData kusoRockerMsg[17] = {
    { 0, 0, "Baby!\0What do you need?\0\0" },
    { 0x1, 0, "Thank you, baby!\0Thanks to you, I've gotten\0all big, baby!\0" },
    { 0x1, 0, "Even though I'm just a kid from\0the slums... you were kind, baby!\0Please take this, baby!\0\0" },
    { 0x1, 0, "Use that in the field and call\0me anytime, baby!\0\0" },
    { 0, 0, "On Saturday night, once I get\0started, you can't stop me, baby!\0\0" },
    { 0x1, 0, "Although I've gotten all big...\0baby, there's no need for two\0Rocker Grunties, baby!\0" },
    { 0, 0, "Goodbye, baby! My sweet honey!\0\0\0" },
    { 0, 0, "How about we trade my\0burning soul for what you\0got that's hot, baby?\0" },
    { 0, 0, "Real hot, baby...\0\0\0" },
    { 0, 0, "I'm burnin' up, baby...\0\0\0" },
    { 0, 0, "I'm catchin' fire, baby...\0\0\0" },
    { 0x1, 0, "Thank you, baby!\0Thanks to you, I've gotten\0all big, baby!\0" },
    { 0, 0, "On Saturday night, once I get\0started, you can't stop me, baby!\0\0" },
    { 0, 0, "What'll you trade, baby?\0\0\0" },
    { 0, 0, "OK with that, baby?\0OK, baby!\0\0" },
    { 0, 0, "Wanna trade again, baby?\0\0\0" },
    { 0, 0, "Until next time, baby!!\0\0\0" },
};

ccEvMsgData kusoWoodMsg[22] = {
    { 0x100, 0, "Heh heh! Can I help ya?\0\0\0" },
    { 0x1, 0, "Heh heh! Thank ye much!\0I feel like a new man!\0\0" },
    { 0x1, 0, "In return for your loving care,\0will you accept this?\0\0" },
    { 0x1, 0, "Just use that in the field\0to call me.\0\0" },
    { 0, 0, "Don't worry...\0Let an old man repay his debt...\0\0" },
    { 0x1, 0, "It's a shame...\0But this town needs only one\0Woody Grunty... ya hear!?\0" },
    { 0, 0, "So long!\0You have my gratitude...\0\0" },
    { 0, 0, "Even a codger like me has a\0\"rare item\" or two...\0Well now, wanna trade for one?\0" },
    { 0x1, 0, "I know it...\0\0\0" },
    { 0, 0, "I know darn good and well, just\0how much you've adventured.\0\0" },
    { 0x1, 0, "You...\0\0\0" },
    { 0x1, 0, "You're the splitting image of my son!\0\0\0" },
    { 0x1, 0, "Heh heh heh...\0\0\0" },
    { 0, 0, "I lied.\0Forgive me.\0\0" },
    { 0x1, 0, "It's as if... this old man\0were created by you...\0\0" },
    { 0, 0, "So how can I possibly refuse\0your request?\0\0" },
    { 0x1, 0, "Heh heh! Golly me!\0It's like I've been reborn!\0\0" },
    { 0, 0, "Don't worry...\0Let an old man repay his debt...\0\0" },
    { 0, 0, "Now... which one will you trade?\0\0\0" },
    { 0, 0, "That's the one?\0Alrighty, then!\0\0" },
    { 0, 0, "Looking to trade again?\0\0\0" },
    { 0, 0, "Next time, then!!\0\0\0" },
};

ccEvMsgData kiteSelfTalk[1] = {
    { 0x100, "#0", "(No sense being here...)\0\0\0" },
};
