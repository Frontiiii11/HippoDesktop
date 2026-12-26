// HippoGram: own game in the bio and friends' games from Steam.
#pragma once

class UserData;

namespace Main {
class Session;
} // namespace Main

namespace Window {
class SessionController;
} // namespace Window

namespace HippoGames {

// Starts checking for a running game once per session.
void Watch(not_null<Main::Session*> session);

// Empty if unknown. Refreshes from Steam in the background when stale.
[[nodiscard]] QString FriendStatus(not_null<UserData*> user);
[[nodiscard]] rpl::producer<> Updates();

void ShowBox(
	not_null<Window::SessionController*> controller,
	not_null<UserData*> user);

} // namespace HippoGames
