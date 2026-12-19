#ifndef NAMEMSG_H
#define NAMEMSG_H

#include "pc_language.h"

// Read where they're used: in the language in use, its name there first (pc_language.h).
inline const char* PC_TrName(const char* name, const char* english)
{
    const char* text = PC_Text(name);
    return text ? text : english;
}

// Multiline prompts use NUL-separated lines. STR_WARNING is Shift-JIS.
#define STR_YES PC_TrName("STR_YES", "YES")
#define STR_NO PC_TrName("STR_NO", "NO")
#define STR_YES_J PC_TrName("STR_YES_J", "YES")
#define STR_NO_J PC_TrName("STR_NO_J", "NO")
#define STR_LV PC_TrName("STR_LV", "Lv. ")
#define STR_ALLTIME PC_TrName("STR_ALLTIME", "Time")
#define STR_NODETA PC_TrName("STR_NODETA", "Unused")
#define STR_NORES PC_TrName("STR_NORES", "Don't reply")
#define STR_SEND_COMP PC_TrName("STR_SEND_COMP", "Reply sent.")
#define STR_SEL_REMAIL PC_TrName("STR_SEL_REMAIL", "Choose reply e-mail.")
#define STR_SEND_MAIL PC_TrName("STR_SEND_MAIL", "Send e-mail?")
#define STR_NEWMAIL PC_TrName("STR_NEWMAIL", "You have new mail.")
#define STR_MEMORYCARD PC_TrName("STR_MEMORYCARD", "MEMORY CARD")
#define STR_SLOT1 PC_TrName("STR_SLOT1", "slot 1")
#define STR_SLOT2 PC_TrName("STR_SLOT2", "slot 2")
#define STR_DATA PC_TrName("STR_DATA", "Data")
#define STR_CLEAR PC_TrName("STR_CLEAR", " Data Flag")
#define STR_PARODY PC_TrName("STR_PARODY", " Parody Mode")
#define STR_STR_MODE PC_TrName("STR_STR_MODE", "Movie Mode")
#define STR_SND_MODE PC_TrName("STR_SND_MODE", "Sound Mode")
#define STR_NOFLG_DETA PC_TrName("STR_NOFLG_DETA", "No Data Flag")
#define STR_STR_LOCK PC_TrName("STR_STR_LOCK", "#YClear the game#W\0for #YVol.\0#W movies.\0Watch movies \0you've obtained.\0" "Change desktop \0music.\0???\0#YClear the game#W.\0Cannot be used in\0Parody Mode.\0" "This movie cannot be viewed\0in Japanese.\0To view movies from a previous part\0" "in Japanese, please use the\0corresponding disc.\0Otherwise switch the voiceover\0" "to English.\0\0")
#define STR_MAIL PC_TrName("STR_MAIL", "You have \0 new mail.\0No new mail.\0 new mails.\0")
static const char* const STR_WARNING = "\x89\xB9\x93\xC7\x82\xDD\x93\xFC\x97\xCD\x82\xB5\x82\xC4\x82\xAD\x82\xBE\x82\xB3\x82\xA2\0";
#define STR_NAME PC_TrName("STR_NAME", "Please enter your last name.\0\0")
#define STR_SUR_NAME PC_TrName("STR_SUR_NAME", "Please enter your user name.\0\0")
#define STR_GAME_NAME PC_TrName("STR_GAME_NAME", "Please enter your character's\0name.\0")
#define STR_NAME_RESET PC_TrName("STR_NAME_RESET", "Resetting last name.\0\0")
#define STR_SURNAME_RESET PC_TrName("STR_SURNAME_RESET", "Change to default settings.\0\0")
#define STR_GAMENAME_RESET PC_TrName("STR_GAMENAME_RESET", "Change to default settings.\0\0")
#define STR_ENTER2 PC_TrName("STR_ENTER2", "\0\0")
#define STR_ALLNAME_RESET PC_TrName("STR_ALLNAME_RESET", "Start from previous field.\0\0")
#define STR_ERR_NAME PC_TrName("STR_ERR_NAME", "Please enter name.\0Cannot return further.\0That character name is already\0in use. Choose another.\0")
#define STR_AFFIRMATION2 PC_TrName("STR_AFFIRMATION2", "Registering name.\0Proceed?\0")
#define STR_ENTRY_NAME PC_TrName("STR_ENTRY_NAME", "Your Name\0")
#define STR_ENTRY_GAME_NAME PC_TrName("STR_ENTRY_GAME_NAME", "Character Name\0")
#define STR_INFO_MSG_0 PC_TrName("STR_INFO_MSG_0", "Registration process for\0\"The World\" is finished.\0")
#define STR_INFO_MSG_1 PC_TrName("STR_INFO_MSG_1", "Reconfirming your name and\0character name.\0")
#define STR_INFO_MSG_2 PC_TrName("STR_INFO_MSG_2", "User registration is approved.\0\0")
#define STR_INFO_MSG_3 PC_TrName("STR_INFO_MSG_3", "To start the game, select\0\"The World\" from your desktop.\0")
#define STR_INFO_MSG_4 PC_TrName("STR_INFO_MSG_4", "Please enjoy \"The World.\"\0\0")
#define STR_INFO_MSG_5 PC_TrName("STR_INFO_MSG_5", "Registering your first name.\0\0")
#define STR_INFO_MSG_6 PC_TrName("STR_INFO_MSG_6", "Registering character name.\0for use in the game.\0")

// The lists of them, as functions: InfoMsg(i)
inline const char* NameInfoBlock(int i)
{
    static const char* const english[3] = {
        "#G\0User Name\0Character Name\0",
        "\0#GUser Name\0Character Name\0",
        "\0User Name\0#GCharacter Name\0",
    };
    static const char* const names[3] = { "NameInfoBlock/0", "NameInfoBlock/1", "NameInfoBlock/2" };
    return PC_TrName(names[i], english[i]);
}

inline const char* InfoMsg(int i)
{
    const char* const all[] = { STR_INFO_MSG_0, STR_INFO_MSG_1, STR_INFO_MSG_2, STR_INFO_MSG_3, STR_INFO_MSG_4, STR_INFO_MSG_5, STR_INFO_MSG_6 };
    return all[i];
}

inline const char* ResetMsg(int i)
{
    const char* const all[] = { STR_NAME_RESET, STR_SURNAME_RESET, STR_GAMENAME_RESET };
    return all[i];
}

inline const char* StrMsg(int i)
{
    const char* const all[] = { STR_NAME, STR_SUR_NAME, STR_GAME_NAME, STR_ERR_NAME };
    return all[i];
}

#endif
