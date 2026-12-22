#include <Geode/Geode.hpp>
#include <Geode/modify/CustomSongWidget.hpp>
#include <Geode/utils/web.hpp>
#include <algorithm>
#include <cctype>

using namespace geode::prelude;

static std::string lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

static std::string artistURL(std::string const& name) {
    bool simple = !name.empty() && std::all_of(name.begin(), name.end(), [](unsigned char c) {
        return std::isalnum(c) || c == '-';
    });
    if (simple) return "https://" + lower(name) + ".newgrounds.com/audio";

    std::string query;
    for (unsigned char c : name) {
        if (std::isalnum(c)) query += static_cast<char>(c);
        else query += fmt::format("%{:02X}", c);
    }
    return "https://www.newgrounds.com/search/conduct/audio?terms=" + query;
}

struct Song {
    int id;
    std::string name;
};

static std::string clean(std::string s) {
    string::replaceIP(s, "&quot;", "\"");
    string::replaceIP(s, "&#039;", "'");
    string::replaceIP(s, "&amp;", "&");
    return s;
}

// reads song IDs and names from a Newgrounds audio page
static std::vector<Song> parseSongs(std::string const& html) {
    std::vector<Song> songs;
    std::string const key = "/audio/listen/";
    size_t pos = 0;
    while ((pos = html.find(key, pos)) != std::string::npos) {
        pos += key.size();
        size_t end = pos;
        while (end < html.size() && std::isdigit(static_cast<unsigned char>(html[end]))) ++end;
        auto id = numFromString<int>(html.substr(pos, end - pos)).unwrapOr(0);
        if (id <= 0) continue;
        if (std::any_of(songs.begin(), songs.end(), [&](Song const& s) { return s.id == id; })) continue;

        auto block = html.substr(end, html.find("</a>", end) - end);
        std::string name;
        auto start = block.find("title=\"");
        if (start != std::string::npos) {
            start += 7;
            name = block.substr(start, block.find('"', start) - start);
        }
        else if ((start = block.find("<h4>")) != std::string::npos) {
            start += 4;
            name = block.substr(start, block.find("</h4>", start) - start);
        }
        if (!name.empty()) songs.push_back({ id, clean(name) });
    }
    return songs;
}

class AuthorPopup : public geode::Popup {
protected:
    std::string m_artist;
    std::vector<Song> m_songs;
    ScrollLayer* m_scroll = nullptr;
    CCLabelBMFont* m_status = nullptr;
    async::TaskHolder<web::WebResponse> m_request;

    bool init(std::string const& artist) {
        if (!Popup::init(340.f, 240.f)) return false;
        m_artist = artist;
        this->setTitle(artist.c_str());

        m_scroll = ScrollLayer::create({ 300.f, 140.f });
        m_scroll->setPosition({ 20.f, 50.f });
        m_mainLayer->addChild(m_scroll);

        m_status = CCLabelBMFont::create("Loading...", "bigFont.fnt");
        m_status->setScale(.35f);
        m_status->setPosition({ 170.f, 198.f });
        m_mainLayer->addChild(m_status);

        // saved songs first, so it works without internet
        if (auto all = MusicDownloadManager::sharedState()->getDownloadedSongs()) {
            for (auto song : CCArrayExt<SongInfoObject*>(all)) {
                if (lower(song->m_artistName) == lower(artist)) {
                    m_songs.push_back({ song->m_songID, song->m_songName });
                }
            }
        }
        this->showSongs();
        this->loadOnline();

        auto web = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Newgrounds"), this, menu_selector(AuthorPopup::onWeb)
        );
        web->setPosition({ 170.f, 27.f });
        m_buttonMenu->addChild(web);
        return true;
    }

    void showSongs() {
        auto content = m_scroll->m_contentLayer;
        content->removeAllChildren();

        float row = 30.f;
        float height = std::max(140.f, row * m_songs.size());
        content->setContentSize({ 300.f, height });

        float y = height - row / 2;
        for (auto const& song : m_songs) {
            auto name = CCLabelBMFont::create(song.name.c_str(), "bigFont.fnt");
            name->setAnchorPoint({ 0.f, .5f });
            name->setPosition({ 5.f, y });
            name->limitLabelWidth(200.f, .5f, .1f);
            content->addChild(name);

            auto menu = CCMenu::create();
            menu->setPosition({ 260.f, y });
            auto btn = CCMenuItemSpriteExtra::create(
                ButtonSprite::create("Copy ID", "goldFont.fnt", "GJ_button_01.png", .6f),
                this, menu_selector(AuthorPopup::onCopy)
            );
            btn->setScale(.7f);
            btn->m_baseScale = .7f;
            btn->setTag(song.id);
            menu->addChild(btn);
            content->addChild(menu);
            y -= row;
        }
        m_scroll->moveToTop();
    }

    void showOffline() {
        m_status->setString(m_songs.empty() ? "Can't load. No saved songs." : "Can't load. Saved songs only.");
    }

    void loadOnline() {
        auto url = artistURL(m_artist);
        // only simple names have their own Newgrounds page
        if (url.find(".newgrounds.com/audio") == std::string::npos || url.find("search") != std::string::npos) {
            m_status->setString("Saved songs only");
            return;
        }
        m_request.spawn(
            web::WebRequest().userAgent("Mozilla/5.0").timeout(asp::Duration::fromSecs(10)).get(url),
            [this](web::WebResponse res) {
                if (!res.ok()) return this->showOffline();
                auto songs = parseSongs(res.string().unwrapOr(""));
                if (songs.empty()) return this->showOffline();
                m_songs = std::move(songs);
                m_status->setString("Songs from Newgrounds");
                this->showSongs();
            }
        );
    }

    void onCopy(CCObject* sender) {
        clipboard::write(std::to_string(sender->getTag()));
        Notification::create("Song ID copied", NotificationIcon::Success)->show();
    }

    void onWeb(CCObject*) {
        web::openLinkInBrowser(artistURL(m_artist));
    }

public:
    static AuthorPopup* create(std::string const& artist) {
        auto ret = new AuthorPopup();
        if (ret->init(artist)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

class $modify(AuthorWidget, CustomSongWidget) {
    void updateSongInfo() {
        CustomSongWidget::updateSongInfo();

        if (!m_buttonMenu || !m_artistLabel) return;
        m_buttonMenu->removeChildByID("author-button"_spr);

        // only in the editor
        if (!LevelEditorLayer::get() || !m_songInfoObject) return;
        if (m_songInfoObject->m_artistName.empty() || !m_artistLabel->isVisible()) return;

        auto size = m_artistLabel->getScaledContentSize();
        auto area = CCNode::create();
        area->setContentSize(size);

        auto button = CCMenuItemSpriteExtra::create(
            area, this, menu_selector(AuthorWidget::onAuthor)
        );
        button->setID("author-button"_spr);

        auto anchor = m_artistLabel->getAnchorPoint();
        auto center = m_artistLabel->getPosition() + CCPoint{
            (.5f - anchor.x) * size.width,
            (.5f - anchor.y) * size.height
        };
        auto world = m_artistLabel->getParent()->convertToWorldSpace(center);
        button->setPosition(m_buttonMenu->convertToNodeSpace(world));
        m_buttonMenu->addChild(button);
    }

    void onAuthor(CCObject*) {
        if (!m_songInfoObject) return;
        AuthorPopup::create(m_songInfoObject->m_artistName)->show();
    }
};
