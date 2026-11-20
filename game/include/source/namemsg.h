// Each TU gets its own copies; original header name unknown
#ifndef NAMEMSG_H
#define NAMEMSG_H

// NUL-separated lines, empty line ends; STR_WARNING is Shift-JIS
static char* STR_YES = "YES\0";
static char* STR_NO = "NO\0";
static char* STR_YES_J = "YES";
static char* STR_NO_J = "NO";
static char* STR_LV = "Lv. ";
static char* STR_ALLTIME = "Time";
static char* STR_NODETA = "Unused";
static char* STR_NORES = "Don't reply\0";
static char* STR_SEND_COMP = "Reply sent.\0";
static char* STR_SEL_REMAIL = "Choose reply e-mail.\0";
static char* STR_SEND_MAIL = "Send e-mail?\0";
static char* STR_NEWMAIL = "You have new mail.\0";
static char* STR_MEMORYCARD = "MEMORY CARD\0";
static char* STR_SLOT1 = "slot 1";
static char* STR_SLOT2 = "slot 2";
static char* STR_DATA = "Data";
static char* STR_CLEAR = " Data Flag\0";
static char* STR_PARODY = " Parody Mode";
static char* STR_STR_MODE = "Movie Mode";
static char* STR_SND_MODE = "Sound Mode";
static char* STR_NOFLG_DETA = "No Data Flag\0";
static char* STR_STR_LOCK = "#YClear the game#W\0for #YVol.\0#W movies.\0Watch movies \0you've obtained.\0"
                            "Change desktop \0music.\0???\0#YClear the game#W.\0Cannot be used in\0Parody Mode.\0";
static char* STR_MAIL = "You have \0 new mail.\0No new mail.\0 new mails.\0";
static char* STR_WARNING = "\x89\xB9\x93\xC7\x82\xDD\x93\xFC\x97\xCD\x82\xB5\x82\xC4\x82\xAD\x82\xBE\x82\xB3\x82\xA2\0";
// Unused in every unit; its text is unknown
static char* STR_AFFIRMATION;
static char* STR_NAME = "Please enter your last name.\0\0";
static char* STR_SUR_NAME = "Please enter your user name.\0\0";
static char* STR_GAME_NAME = "Please enter your character's\0name.\0";
static char* STR_NAME_RESET = "Resetting last name.\0\0";
static char* STR_SURNAME_RESET = "Change to default settings.\0\0";
static char* STR_GAMENAME_RESET = "Change to default settings.\0\0";
static char* STR_ENTER2 = "\0\0";
static char* STR_ALLNAME_RESET = "Start from previous field.\0\0";
static char* STR_ERR_NAME = "Please enter name.\0Cannot return further.\0That character name is already\0in use. Choose another.\0";
static char* STR_AFFIRMATION2 = "Registering name.\0Proceed?\0";
static char* STR_ENTRY_NAME = "Your Name\0";
static char* STR_ENTRY_GAME_NAME = "Character Name\0";
static char* STR_INFO_MSG_0 = "Registration process for\0\"The World\" is finished.\0";
static char* STR_INFO_MSG_1 = "Reconfirming your name and\0character name.\0";
static char* STR_INFO_MSG_2 = "User registration is approved.\0\0";
static char* STR_INFO_MSG_3 = "To start the game, select\0\"The World\" from your desktop.\0";
static char* STR_INFO_MSG_4 = "Please enjoy \"The World.\"\0\0";
static char* STR_INFO_MSG_5 = "Registering your first name.\0\0";
static char* STR_INFO_MSG_6 = "Registering character name.\0for use in the game.\0";

static char* NameInfoBlock[3] = {
    "#G\0User Name\0Character Name\0",
    "\0#GUser Name\0Character Name\0",
    "\0User Name\0#GCharacter Name\0",
};
// Unused in every unit; their contents are unknown
static char* ModeBlock[5];
static char* MenuBlock[4];

static char* InfoMsg[] = {
    STR_INFO_MSG_0, STR_INFO_MSG_1, STR_INFO_MSG_2, STR_INFO_MSG_3, STR_INFO_MSG_4, STR_INFO_MSG_5, STR_INFO_MSG_6,
};
static char* ResetMsg[] = { STR_NAME_RESET, STR_SURNAME_RESET, STR_GAMENAME_RESET };
static char* StrMsg[] = { STR_NAME, STR_SUR_NAME, STR_GAME_NAME, STR_ERR_NAME };

#endif
