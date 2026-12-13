#include <Geode/Geode.hpp>
#include <Geode/modify/LevelCell.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <unordered_map>
#include <vector>
#include <sstream>

using namespace geode::prelude;

// ---------------------------------------------------------------
//  Список лиц (картинки лежат в resources/faces/)
// ---------------------------------------------------------------
struct FaceInfo {
    const char* name;   // название демона
    const char* tier;   // для какой сложности подходит
    const char* file;   // png
};

static const std::vector<FaceInfo> FACES = {
    {"Rustfang",       "Easy Demon",     "rustfang.png"},
    {"Crimson Warden", "Medium Demon",   "crimson_warden.png"},
    {"Dread Horn",     "Hard Demon",     "dread_horn.png"},
    {"Bone Crown",     "Insane Demon",   "bone_crown.png"},
    {"Quad Fury",      "Extreme Demon",  "quad_fury.png"},
    {"Blood Lotus",    "Extreme Demon",  "blood_lotus.png"},
    {"Ash Maw",        "Extreme Demon",  "ash_maw.png"},
    {"Eclipse Fiend",  "Top Extreme",    "eclipse_fiend.png"},
    {"Agony Reaper",   "Hardest / Open Window", "agony_reaper.png"},
};

// Стартовая раскладка (при первом запуске). Дальше игрок меняет её
// сам в игре кнопкой на странице уровня. Формат: "ID:файл;ID:файл"
static const char* DEFAULT_MAPPING =
    "4284013:rustfang.png;"        // Nine Circles
    "18025697:bone_crown.png;"     // Theory of Everything 2
    "6508283:quad_fury.png;"       // Clubstep
    "10565740:blood_lotus.png;"    // Bloodbath
    "86407629:eclipse_fiend.png";  // Tidal Wave

// ---------------------------------------------------------------
//  Хранение раскладки уровень -> лицо (сохраняется между запусками)
// ---------------------------------------------------------------
static std::unordered_map<int, std::string>& mapping() {
    static std::unordered_map<int, std::string> m;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        auto mod = Mod::get();
        std::string raw = mod->getSavedValue<std::string>("mapping", "");
        if (!mod->getSavedValue<bool>("seeded", false)) {
            raw = DEFAULT_MAPPING;
            mod->setSavedValue<bool>("seeded", true);
            mod->setSavedValue<std::string>("mapping", raw);
        }
        std::stringstream ss(raw);
        std::string item;
        while (std::getline(ss, item, ';')) {
            auto pos = item.find(':');
            if (pos == std::string::npos) continue;
            try {
                m[std::stoi(item.substr(0, pos))] = item.substr(pos + 1);
            } catch (...) {}
        }
    }
    return m;
}

static void saveMapping() {
    std::string raw;
    for (auto& [id, file] : mapping()) {
        if (!raw.empty()) raw += ";";
        raw += std::to_string(id) + ":" + file;
    }
    Mod::get()->setSavedValue<std::string>("mapping", raw);
}

// имя спрайта внутри мода: "<id мода>/<файл>"
static std::string facePath(char const* file) {
    return std::string(Mod::get()->getID()) + "/" + file;
}

// ---------------------------------------------------------------
//  Подмена значка сложности
// ---------------------------------------------------------------
static void applyFace(GJGameLevel* level, CCNode* root) {
    if (!level || !root) return;
    auto it = mapping().find(level->m_levelID.value());
    if (it == mapping().end()) return;

    auto spr = typeinfo_cast<GJDifficultySprite*>(
        root->getChildByIDRecursive("difficulty-sprite")
    );
    if (!spr) return;

    auto tex = CCTextureCache::get()->addImage(facePath(it->second.c_str()).c_str(), false);
    if (!tex) {
        log::warn("Нет текстуры лица: {}", it->second);
        return;
    }
    auto size = tex->getContentSize();

    // уже подменяли это лицо раньше -> просто меняем картинку, размер не трогаем
    if (spr->getUserObject("face-applied"_spr)) {
        spr->setTexture(tex);
        spr->setTextureRect({0, 0, size.width, size.height});
        return;
    }

    float oldW = spr->getContentSize().width;   // размер оригинального значка
    spr->setTexture(tex);
    spr->setTextureRect({0, 0, size.width, size.height});
    float s = size.width > 0.f ? oldW / size.width : 1.f;

    // кольцо Featured / Epic: по центру лица и чуть больше самого лица
    // (размер кольца считается от размера лица, а не от размера старого значка)
    if (auto kids = spr->getChildren()) {
        for (auto kid : CCArrayExt<CCNode*>(kids)) {
            float kw = kid->getContentSize().width;
            if (kw <= 0.f) continue;
            kid->setPosition({size.width / 2.f, size.height / 2.f});
            kid->setScale(size.width * 1.15f / kw);
        }
    }

    float k = static_cast<float>(Mod::get()->getSettingValue<double>("face-scale"));
    spr->setScale(spr->getScale() * s * k);
    spr->setUserObject("face-applied"_spr, CCBool::create(true));
}

// ---------------------------------------------------------------
class FacePopup : public Popup {
protected:
    GJGameLevel* m_lvl = nullptr;
    LevelInfoLayer* m_layer = nullptr;
    int m_idx = 0;
    CCSprite* m_preview = nullptr;
    CCLabelBMFont* m_nameLbl = nullptr;
    CCLabelBMFont* m_tierLbl = nullptr;

    bool init(GJGameLevel* level, LevelInfoLayer* layer) {
        if (!Popup::init(300.f, 240.f)) return false;
        m_lvl = level;
        m_layer = layer;
        this->setTitle("Demon Face");

        // текущее лицо уровня (если задано)
        auto it = mapping().find(level->m_levelID.value());
        if (it != mapping().end()) {
            for (size_t i = 0; i < FACES.size(); i++)
                if (it->second == FACES[i].file) m_idx = (int)i;
        }

        auto lvlName = CCLabelBMFont::create(level->m_levelName.c_str(), "goldFont.fnt");
        lvlName->setScale(0.6f);
        m_mainLayer->addChildAtPosition(lvlName, Anchor::Top, {0, -45});

        m_nameLbl = CCLabelBMFont::create("", "bigFont.fnt");
        m_nameLbl->setScale(0.6f);
        m_mainLayer->addChildAtPosition(m_nameLbl, Anchor::Center, {0, -50});

        m_tierLbl = CCLabelBMFont::create("", "chatFont.fnt");
        m_tierLbl->setScale(0.7f);
        m_mainLayer->addChildAtPosition(m_tierLbl, Anchor::Center, {0, -72});

        // стрелки
        auto left = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
        auto right = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
        right->setFlipX(true);
        auto lb = CCMenuItemSpriteExtra::create(left, this, menu_selector(FacePopup::onPrev));
        auto rb = CCMenuItemSpriteExtra::create(right, this, menu_selector(FacePopup::onNext));
        m_buttonMenu->addChildAtPosition(lb, Anchor::Center, {-115, 15});
        m_buttonMenu->addChildAtPosition(rb, Anchor::Center, {115, 15});

        // кнопки
        auto apply = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Apply"), this, menu_selector(FacePopup::onApply));
        auto remove = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Remove"), this, menu_selector(FacePopup::onRemove));
        m_buttonMenu->addChildAtPosition(apply, Anchor::Bottom, {-55, 28});
        m_buttonMenu->addChildAtPosition(remove, Anchor::Bottom, {55, 28});

        this->refresh();
        return true;
    }

    void refresh() {
        if (m_preview) { m_preview->removeFromParent(); m_preview = nullptr; }
        auto& f = FACES[m_idx];
        m_preview = CCSprite::create(facePath(f.file).c_str());
        if (m_preview) {
            float h = m_preview->getContentSize().height;
            if (h > 0.f) m_preview->setScale(95.f / h);
            m_mainLayer->addChildAtPosition(m_preview, Anchor::Center, {0, 20});
        }
        m_nameLbl->setString(f.name);
        m_tierLbl->setString(f.tier);
    }

    void onPrev(CCObject*) { m_idx = (m_idx + (int)FACES.size() - 1) % (int)FACES.size(); refresh(); }
    void onNext(CCObject*) { m_idx = (m_idx + 1) % (int)FACES.size(); refresh(); }

    void onApply(CCObject*) {
        mapping()[m_lvl->m_levelID.value()] = FACES[m_idx].file;
        saveMapping();
        if (m_layer) applyFace(m_lvl, m_layer);
        Notification::create("Face set!", NotificationIcon::Success)->show();
        this->onClose(nullptr);
    }

    void onRemove(CCObject*) {
        mapping().erase(m_lvl->m_levelID.value());
        saveMapping();
        Notification::create("Removed. Reopen the level to see the default face.",
                             NotificationIcon::Info)->show();
        this->onClose(nullptr);
    }

public:
    static FacePopup* create(GJGameLevel* level, LevelInfoLayer* layer) {
        auto ret = new FacePopup();
        if (ret->init(level, layer)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

// ---------------------------------------------------------------
//  Хуки
// ---------------------------------------------------------------
class $modify(FaceLevelCell, LevelCell) {
    void loadFromLevel(GJGameLevel* level) {
        LevelCell::loadFromLevel(level);
        applyFace(level, m_mainLayer);
    }
};

class $modify(FaceLevelInfoLayer, LevelInfoLayer) {
    bool init(GJGameLevel* level, bool challenge) {
        if (!LevelInfoLayer::init(level, challenge)) return false;
        applyFace(level, this);

        // кнопка "выбрать лицо" в левом меню страницы уровня
        if (auto menu = this->getChildByID("left-side-menu")) {
            auto icon = CCSprite::create(facePath(FACES.back().file).c_str());
            if (icon) {
                icon->setScale(38.f / icon->getContentSize().width);
                auto btn = CCMenuItemSpriteExtra::create(
                    icon, this, menu_selector(FaceLevelInfoLayer::onFace));
                btn->setID("demon-face-button"_spr);
                menu->addChild(btn);
                menu->updateLayout();
            }
        }
        return true;
    }

    void onFace(CCObject*) {
        FacePopup::create(m_level, this)->show();
    }
};
