#include <Geode/Geode.hpp>
#include <Geode/modify/CustomSongWidget.hpp>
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

class AuthorPopup : public geode::Popup {
protected:
    std::string m_artist;

    bool init(std::string const& artist) {
        if (!Popup::init(340.f, 240.f)) return false;
        m_artist = artist;
        this->setTitle(artist.c_str());

        auto size = CCSize{ 300.f, 150.f };
        auto scroll = ScrollLayer::create(size);
        scroll->setPosition({ 20.f, 50.f });
        m_mainLayer->addChild(scroll);

        std::vector<SongInfoObject*> songs;
        if (auto all = MusicDownloadManager::sharedState()->getDownloadedSongs()) {
            for (auto song : CCArrayExt<SongInfoObject*>(all)) {
                if (lower(song->m_artistName) == lower(artist)) songs.push_back(song);
            }
        }

        float row = 30.f;
        float height = std::max(size.height, row * songs.size());
        scroll->m_contentLayer->setContentSize({ size.width, height });

        float y = height - row / 2;
        for (auto song : songs) {
            auto name = CCLabelBMFont::create(song->m_songName.c_str(), "bigFont.fnt");
            name->setAnchorPoint({ 0.f, .5f });
            name->setPosition({ 5.f, y });
            name->limitLabelWidth(200.f, .5f, .1f);
            scroll->m_contentLayer->addChild(name);

            auto menu = CCMenu::create();
            menu->setPosition({ 260.f, y });
            auto btn = CCMenuItemSpriteExtra::create(
                ButtonSprite::create("Copy ID", "goldFont.fnt", "GJ_button_01.png", .6f),
                this, menu_selector(AuthorPopup::onCopy)
            );
            btn->setScale(.7f);
            btn->m_baseScale = .7f;
            btn->setTag(song->m_songID);
            menu->addChild(btn);
            scroll->m_contentLayer->addChild(menu);
            y -= row;
        }
        scroll->moveToTop();

        if (songs.empty()) {
            auto none = CCLabelBMFont::create("No saved songs found", "bigFont.fnt");
            none->setScale(.5f);
            none->setPosition({ 170.f, 125.f });
            m_mainLayer->addChild(none);
        }

        auto web = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Newgrounds"), this, menu_selector(AuthorPopup::onWeb)
        );
        web->setPosition({ 170.f, 27.f });
        m_buttonMenu->addChild(web);
        return true;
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
