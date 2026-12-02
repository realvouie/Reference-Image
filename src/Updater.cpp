// Checks this mod's GitHub releases for a newer version, downloads it over the
// installed .geode in the background, and tells the player on the main menu to
// restart. The repository comes from "links.source" in mod.json.

#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/utils/web.hpp>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <optional>
#include <thread>

using namespace geode::prelude;

namespace {
    std::atomic_bool s_checkStarted = false;
    // Version that has been downloaded and is waiting for a restart.
    std::optional<std::string> s_pendingVersion;
    bool s_popupShown = false;

    constexpr size_t MAX_DOWNLOAD = 64 * 1024 * 1024;

    // File name of this platform's binary inside a .geode package.
    std::string platformBinary(std::string const& id) {
    #if defined(GEODE_IS_WINDOWS)
        return id + ".dll";
    #elif defined(GEODE_IS_ANDROID64)
        return id + ".android64.so";
    #elif defined(GEODE_IS_ANDROID32)
        return id + ".android32.so";
    #elif defined(GEODE_IS_IOS)
        return id + ".ios.dylib";
    #else
        return id + ".dylib";
    #endif
    }

    // Zip files store each entry's name uncompressed, so a plain byte search
    // is enough to tell whether the package has a build for this platform.
    bool packageHas(ByteVector const& bytes, std::string const& name) {
        return std::search(bytes.begin(), bytes.end(), name.begin(), name.end()) != bytes.end();
    }

    std::filesystem::path toFsPath(asp::fs::Path const& p) {
        auto s = p.string();
        return std::filesystem::path(std::u8string(s.begin(), s.end()));
    }

    // "https://github.com/owner/repo(.git)(/...)" -> "owner/repo"
    std::optional<std::string> githubRepo() {
        auto url = Mod::get()->getMetadata().getLinks().getSourceURL();
        if (!url) return std::nullopt;
        constexpr std::string_view prefix = "github.com/";
        auto at = url->find(prefix);
        if (at == std::string::npos) return std::nullopt;
        std::string rest = url->substr(at + prefix.size());
        auto owner = rest.find('/');
        if (owner == std::string::npos) return std::nullopt;
        auto end = rest.find('/', owner + 1);
        std::string repo = rest.substr(0, end);
        if (repo.ends_with(".git")) repo.resize(repo.size() - 4);
        if (repo.find("YOUR_GITHUB_NAME") != std::string::npos) return std::nullopt;
        return repo;
    }

    void showUpdatePopup() {
        if (!s_pendingVersion || s_popupShown) return;
        auto scene = CCDirector::get()->getRunningScene();
        if (!scene || !scene->getChildByType<MenuLayer>(0)) return; // try again next time the menu opens
        s_popupShown = true;

        createQuickPopup(
            "RefImage Updated",
            fmt::format(
                "<cy>RefImage</c> was updated to <cg>{}</c>.\nRestart Geometry Dash to use the new version.",
                *s_pendingVersion
            ),
            "Later", "Restart",
            [](FLAlertLayer*, bool restart) {
                if (restart) game::restart(true);
            }
        );
    }

    // Runs on a background thread. Returns the new version on success.
    Result<std::optional<std::string>> checkAndDownload() {
        auto repo = githubRepo();
        if (!repo) return Ok(std::nullopt); // no GitHub link set, nothing to do

        auto mod = Mod::get();
        auto release = web::WebRequest()
            .userAgent("RefImage-Updater")
            .header("Accept", "application/vnd.github+json")
            .getSync(fmt::format("https://api.github.com/repos/{}/releases/latest", *repo));
        if (!release.ok()) {
            return Err(fmt::format("release check failed (HTTP {})", release.code()));
        }
        auto json = release.json();
        if (json.isErr()) return Err("couldn't read the release info");
        auto info = std::move(json).unwrap();

        auto tag = info["tag_name"].asString();
        if (tag.isErr()) return Err("release has no tag");
        auto latest = VersionInfo::parse(tag.unwrap());
        if (latest.isErr()) return Err(fmt::format("release tag '{}' isn't a version", tag.unwrap()));
        if (!(latest.unwrap() > mod->getVersion())) return Ok(std::nullopt); // already up to date

        // Find the packaged mod among the release's files.
        std::string wanted = mod->getID() + ".geode";
        std::string downloadURL;
        if (auto assets = info["assets"].asArray(); assets.isOk()) {
            for (auto const& asset : assets.unwrap()) {
                if (asset["name"].asString().unwrapOr("") == wanted) {
                    downloadURL = asset["browser_download_url"].asString().unwrapOr("");
                    break;
                }
            }
        }
        if (downloadURL.empty()) return Err(fmt::format("release {} has no {}", tag.unwrap(), wanted));

        auto file = web::WebRequest().userAgent("RefImage-Updater").getSync(downloadURL);
        if (!file.ok()) return Err(fmt::format("download failed (HTTP {})", file.code()));
        auto const& bytes = file.data();
        // A .geode is a zip; refuse anything else (an error page, a truncated file...).
        if (bytes.size() < 1024 || bytes[0] != 'P' || bytes[1] != 'K') {
            return Err("downloaded file isn't a valid .geode");
        }
        if (bytes.size() > MAX_DOWNLOAD) {
            return Err("downloaded file is unexpectedly large");
        }
        // A release built on one PC only has the Windows binary. Installing it on
        // Android or Mac would stop the mod from loading, so skip it there.
        if (!packageHas(bytes, platformBinary(mod->getID()))) {
            return Err(fmt::format("release {} has no build for this platform", tag.unwrap()));
        }

        // Write next to the installed package, then swap it in, so a failed
        // download never leaves a broken mod behind.
        auto target = toFsPath(mod->getPackagePath());
        auto temp = target;
        temp += ".download";
        {
            std::ofstream out(temp, std::ios::binary | std::ios::trunc);
            out.write(reinterpret_cast<char const*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            if (!out) return Err("couldn't save the update to disk");
        }
        std::error_code ec;
        std::filesystem::rename(temp, target, ec);
        if (ec) {
            std::filesystem::remove(temp, ec);
            return Err("couldn't replace the installed mod (is the file in use?)");
        }
        return Ok(latest.unwrap().toVString());
    }

    void startUpdateCheck() {
        if (s_checkStarted.exchange(true)) return;
        if (!Mod::get()->getSettingValue<bool>("auto-update")) return;

        std::thread([] {
            auto result = checkAndDownload();
            queueInMainThread([result = std::move(result)]() mutable {
                if (result.isErr()) {
                    log::warn("Auto-update: {}", result.unwrapErr());
                    return;
                }
                if (auto version = std::move(result).unwrap()) {
                    log::info("Auto-update: downloaded {}, restart to apply", *version);
                    s_pendingVersion = std::move(*version);
                    showUpdatePopup();
                }
            });
        }).detach();
    }
}

class $modify(RefUpdaterMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;

        startUpdateCheck();

        // If an update finished while the player was elsewhere, tell them once the
        // menu is on screen (a popup shown during init would go to the old scene).
        if (s_pendingVersion && !s_popupShown) {
            this->runAction(CCSequence::create(
                CCDelayTime::create(0.6f),
                CallFuncExt::create([] { showUpdatePopup(); }),
                nullptr
            ));
        }
        return true;
    }
};
