#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <borealis/core/activity.hpp>
#include <borealis/core/bind.hpp>
#include <borealis/views/button.hpp>
#include <borealis/views/label.hpp>

// First start of the HypeTV build: asks for the HypeTV developer code (123
// by default), resolves the two test lists through POST /api/dev and saves
// the selected list as a normal Xtream account.
class HypeTvSetupActivity : public brls::Activity {
  public:
    HypeTvSetupActivity() = default;
    ~HypeTvSetupActivity() override;

    CONTENT_FROM_XML_RES("activity/hypetv_setup.xml");

    void onContentAvailable() override;

  private:
    BRLS_BIND(brls::Label, statusLabel, "statusLabel");
    BRLS_BIND(brls::Button, loginButton, "loginButton");
    BRLS_BIND(brls::Button, codeButton, "codeButton");

    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true);
    bool busy = false;

    void askForCode();
    void requestCode(const std::string& code);
    void showLists(const std::string& key, const std::vector<std::pair<std::string, std::string>>& lists);
    void activateList(const std::string& key, const std::string& listId, const std::string& listName);
    void setStatus(const std::string& text, bool error = false);
    void setBusy(bool value);
};
