#pragma once

#include "mac_client.h"

namespace stud::ui::customization {

// Earlier Stud versions could replace and recolour the client's own files; Roblox's terms
// forbid changing them. Puts back every file one of those replaced and removes every file
// one added, so the client is as Roblox shipped it. Nothing to do on a clean build.
void restore(const client::Build& build);

}  // namespace stud::ui::customization
