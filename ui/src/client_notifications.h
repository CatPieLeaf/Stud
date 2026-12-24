#pragma once

#include <QString>

// The notifications Roblox itself sends, such as a friend's invitation, shown on the desktop.
namespace stud::ui::client_notifications {

// The socket the client sends them to (ROSEMARY_USER_NOTIFICATIONS), Studio's apart.
QString socket_path(bool studio);

// Shows what arrives there until Stud exits, and tells the client what was clicked. A second call
// does nothing.
void listen(bool studio);

}
