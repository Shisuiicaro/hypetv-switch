#include "activity/hypetv_setup_activity.hpp"

#include <cstdlib>
#include <thread>

#include <borealis/core/application.hpp>
#include <borealis/core/ime.hpp>
#include <borealis/core/thread.hpp>
#include <borealis/views/button.hpp>
#include <borealis/views/dialog.hpp>
#include <borealis/views/label.hpp>
#include <cpr/cpr.h>
#include <nanovg.h>
#include <nlohmann/json.hpp>

#include "utils/activity_helper.hpp"
#include "utils/config_helper.hpp"

namespace {

constexpr const char* kDevEndpoint = "https://hypetvbr.com/api/dev";
constexpr const char* kApiRoot     = "https://hypetvbr.com/api/x/k/";

std::string fieldToString(const nlohmann::json& object, const char* key) {
    if (!object.contains(key)) return "";
    const auto& field = object[key];
    if (field.is_string()) return field.get<std::string>();
    if (field.is_number()) return field.dump();
    return "";
}

int fieldToInt(const nlohmann::json& object, const char* key) {
    if (!object.contains(key)) return 0;
    const auto& field = object[key];
    if (field.is_number()) return field.get<int>();
    if (field.is_string()) {
        try {
            return std::stoi(field.get<std::string>());
        } catch (...) {
            return 0;
        }
    }
    return 0;
}

}  // namespace

HypeTvSetupActivity::~HypeTvSetupActivity() {
    alive->store(false);
}

void HypeTvSetupActivity::onContentAvailable() {
    loginButton->setStyle(&brls::BUTTONSTYLE_PRIMARY);
    codeButton->setStyle(&brls::BUTTONSTYLE_BORDERED);

    loginButton->registerClickAction([this](brls::View*) {
        requestCode("123");
        return true;
    });
    codeButton->registerClickAction([this](brls::View*) {
        askForCode();
        return true;
    });

    this->registerAction("Fechar", brls::ControllerButton::BUTTON_START, [](brls::View*) {
        brls::Application::quit();
        return true;
    });
}

void HypeTvSetupActivity::askForCode() {
    if (busy) return;
    brls::Application::getImeManager()->openForText(
        [this](std::string text) {
            if (!text.empty()) requestCode(text);
        },
        "Código HypeTV", "Digite o código de acesso", 24, "123", 0);
}

void HypeTvSetupActivity::requestCode(const std::string& code) {
    if (busy) return;
    setBusy(true);
    setStatus("Conectando à HypeTV...");

    auto aliveFlag = alive;
    std::thread([this, code, aliveFlag]() {
        nlohmann::json body;
        body["code"] = code;

        cpr::Response response = cpr::Post(
            cpr::Url{kDevEndpoint}, cpr::Body{body.dump()},
            cpr::Header{{"Content-Type", "application/json"}, {"User-Agent", "HypeTV-Switch/1.0"}},
            cpr::VerifySsl{false}, cpr::Timeout{25000});

        std::string key;
        std::string error;
        std::vector<std::pair<std::string, std::string>> lists;

        if (response.error.code != cpr::ErrorCode::OK) {
            error = "Não foi possível falar com a HypeTV. Verifique a internet e tente de novo.";
        } else if (response.status_code < 200 || response.status_code >= 300) {
            error = "A HypeTV respondeu " + std::to_string(response.status_code) + ". Tente de novo.";
        } else {
            nlohmann::json data = nlohmann::json::parse(response.text, nullptr, false);
            if (data.is_discarded() || !data.is_object()) {
                error = "Resposta inválida da HypeTV.";
            } else {
                key = fieldToString(data, "key");
                if (data.contains("lists") && data["lists"].is_array()) {
                    for (const auto& item : data["lists"]) {
                        if (!item.is_object()) continue;
                        std::string id   = fieldToString(item, "id");
                        std::string name = fieldToString(item, "name");
                        if (!id.empty()) lists.emplace_back(id, name.empty() ? "Lista " + id : name);
                    }
                }
                if (key.empty() || lists.empty()) error = "O código não devolveu nenhuma lista de teste.";
            }
        }

        brls::sync([this, aliveFlag, key, error, lists]() {
            if (!aliveFlag->load()) return;
            setBusy(false);
            if (!error.empty()) {
                setStatus(error, true);
                return;
            }
            setStatus("");
            showLists(key, lists);
        });
    }).detach();
}

void HypeTvSetupActivity::showLists(const std::string& key,
                                     const std::vector<std::pair<std::string, std::string>>& lists) {
    auto* dialog = new brls::Dialog("Escolha a lista que deseja usar");
    auto aliveFlag = alive;

    for (size_t i = 0; i < lists.size() && i < 2; i++) {
        const std::string id   = lists[i].first;
        const std::string name = lists[i].second;
        dialog->addButton(name, [this, key, id, name, aliveFlag]() {
            if (aliveFlag->load()) activateList(key, id, name);
        });
    }
    dialog->addButton("Cancelar", []() {});
    dialog->open();
}

void HypeTvSetupActivity::activateList(const std::string& key, const std::string& listId,
                                        const std::string& listName) {
    if (busy) return;
    setBusy(true);
    setStatus("Entrando em " + listName + "...");

    auto aliveFlag = alive;
    std::thread([this, key, listId, listName, aliveFlag]() {
        const std::string server = std::string(kApiRoot) + key + "/" + listId;

        cpr::Response response = cpr::Get(
            cpr::Url{server + "/player_api.php?username=-&password=-"},
            cpr::Header{{"User-Agent", "HypeTV-Switch/1.0"}}, cpr::VerifySsl{false}, cpr::Timeout{25000});

        std::string error;
        if (response.error.code != cpr::ErrorCode::OK) {
            error = "A lista não respondeu. Verifique a internet e tente de novo.";
        } else if (response.status_code < 200 || response.status_code >= 300) {
            error = "A lista respondeu " + std::to_string(response.status_code) + ".";
        } else {
            nlohmann::json data = nlohmann::json::parse(response.text, nullptr, false);
            if (data.is_discarded() || !data.contains("user_info") ||
                fieldToInt(data["user_info"], "auth") != 1) {
                error = "Login da lista inválido.";
            }
        }

        brls::sync([this, aliveFlag, server, error, listName]() {
            if (!aliveFlag->load()) return;
            if (!error.empty()) {
                setBusy(false);
                setStatus(error, true);
                return;
            }

            auto& config = ProgramConfig::instance();
            config.setSettingItem(SettingItem::IPTV_MODE, 1);
            config.setXtreamServerUrl(server);
            config.setXtreamUsername("-");
            config.setXtreamPassword("-");
            config.setXtreamEnabled(true);
            config.setSettingItem(SettingItem::XTREAM_CONTENT_TYPE, 0);
            config.setSettingItem(SettingItem::XTREAM_AUTO_REFRESH, 1);
            config.setSettingItem(SettingItem::APP_THEME, 2);
            config.setSettingItem(SettingItem::PLAYER_HWDEC, 1);
            config.setSettingItem(SettingItem::PLAYER_LOW_QUALITY, 0);
            config.setSettingItem(SettingItem::TMDB_ENABLED, 0);
            config.save();

            setStatus("Lista pronta. Abrindo a HypeTV...");
            // The setup screen stays below the main screen; MainActivity owns the
            // back button from here, so the user never returns to this screen.
            Intent::openMain();
        });
    }).detach();
}

void HypeTvSetupActivity::setStatus(const std::string& text, bool error) {
    statusLabel->setText(text);
    statusLabel->setTextColor(error ? nvgRGB(255, 118, 118) : nvgRGB(163, 163, 178));
    statusLabel->setVisibility(text.empty() ? brls::Visibility::GONE : brls::Visibility::VISIBLE);
}

void HypeTvSetupActivity::setBusy(bool value) {
    busy = value;
    loginButton->setState(value ? brls::ButtonState::DISABLED : brls::ButtonState::ENABLED);
    codeButton->setState(value ? brls::ButtonState::DISABLED : brls::ButtonState::ENABLED);
}
