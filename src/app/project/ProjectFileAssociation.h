#ifndef OURPAINT_WASM
#ifndef OURPAINT_APP_PROJECT_PROJECT_FILE_ASSOCIATION_H
#define OURPAINT_APP_PROJECT_PROJECT_FILE_ASSOCIATION_H

namespace app::ProjectFileAssociation {
bool isSupported() noexcept;
bool isRegistered();
bool registerApplication();
}

#endif  // OURPAINT_APP_PROJECT_PROJECT_FILE_ASSOCIATION_H
#endif