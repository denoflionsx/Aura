// Mail between players in the desktop's mailbox, for mailer.cpp: port/game/net_mail.cpp.
#pragma once

class ccMailData;

const int kPcNewMail = -2; // the number of the row that writes one (PC_NewMailRow)

ccMailData* PC_PlayerMail(int k); // the k-th from another player (the newest last), or 0 after the last
bool PC_IsPlayerMail(int no);
int PC_PlayerMailRead(int no); // one read (1: it was such mail)
ccMailData* PC_NewMailRow();
int PC_PlayerMailState(); // changes as mail comes and as the session does
