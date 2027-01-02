#ifndef NETLOBBY_H
#define NETLOBBY_H

#include "ipxaddr.h"

struct GlobalPacketType;

/*
** Sends the lobby over the network and turns it into a game. The host calls the first group, and the other players the
** second.
*/

/*
** Starts a new lobby with only this player.
*/
void Host_Lobby();

/*
** Copies the players and settings of the dialog into the lobby.
*/
void Update_Hosted_Lobby();

/*
** Sends the lobby to the players that don't have the latest one yet. Call this all the time.
*/
void Send_Lobby();

/*
** Handles a NET_LOBBY_REQUEST message.
*/
void Receive_Lobby_Request(GlobalPacketType const& packet, int length, IPXAddressClass& address);

/*
** Handles a NET_LOBBY_HELLO message from a player.
*/
void Receive_Lobby_Hello(GlobalPacketType const& packet, int length, IPXAddressClass& address);

/*
** Handles a NET_LOBBY_EXTENSION message from the host. Returns true if the values changed.
*/
bool Receive_Lobby_Extension(GlobalPacketType const& packet, int length);

/*
** True if no extension is active, or every player has applied the current extended revision.
*/
bool Lobby_Extension_Synced();

/*
** Name of the first player that has not applied the current lobby extension, or NULL if all have or none is needed.
*/
char const* Lobby_Extension_Waiting_For();

/*
** Sends this player's extension support to the host, and repeats it until the host starts the game.
*/
void Send_Lobby_Hello();

/*
** Handles a NET_LOBBY_STATE message, and tells the host that it has arrived. Returns true if the map or the options have
** changed.
*/
bool Receive_Lobby_State(GlobalPacketType const& packet, int length);

/*
** Hands the lobby to the spawner, just before the scenario is loaded. Returns false if that isn't possible.
*/
bool Start_Lobby_Game();

#endif
