#include "Scenes/Scenes.h"

#include <array>
#include <charconv>
#include <string>

#include "Common/Constants.h"
#include "Common/SceneRouter.h"
#include "UI/Theme.h"
#include "UI/Toast.h"
#include "ui/UIEditBox/UIEditBox.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

class BossTestLayer : public Layer
{
public:
    bool Init(const BossTestConfig& config, BossTestResult result)
    {
        if (!Layer::init()) return false;
        config_ = config;
        theme::AddBackground(this);

        AddLabel("Boss 测试", 42, Vec2(640, 668), theme::kGold);
        AddLabel("独立单机战斗 · 不使用冒险存档，不发放奖励", 18, Vec2(640, 622), theme::kTextDim);
        AddLabel("选择遭遇", 21, Vec2(640, 570), theme::kText);
        const auto& bosses = cts::content::StageBosses();
        for (std::size_t i = 0; i < bosses.size(); ++i)
        {
            const auto boss = bosses[i].boss;
            const std::string text = "阶段 " + std::to_string(bosses[i].stage) + " · " +
                                     std::string(bosses[i].name);
            boss_buttons_[i] = AddButton(text, Size(250, 52),
                Vec2(370.0f + 270.0f * (i % 3), 527.0f - 60.0f * (i / 3)),
                [this, boss]() { config_.boss = boss; Refresh(); });
        }
        boss_buttons_.back() = AddButton("最终阶段 · 巨龙", Size(250, 52), Vec2(640, 407),
            [this]() { config_.boss.reset(); Refresh(); });
        hint_ = AddLabel("", 16, Vec2(640, 363), theme::kTextDim);

        AddLabel("角色", 20, Vec2(245, 313), theme::kText);
        const auto& characters = cts::content::Characters();
        for (std::size_t i = 0; i < characters.size(); ++i)
        {
            const auto hero = characters[i].id;
            character_buttons_[i] = AddButton(std::string(characters[i].name), Size(170, 44),
                Vec2(450.0f + 190.0f * i, 313),
                [this, hero]() { config_.character = hero; Refresh(); });
        }

        AddLabel("构筑", 20, Vec2(245, 256), theme::kText);
        original_ = AddButton("原始构筑", Size(170, 44), Vec2(450, 256),
            [this]() { config_.practice = false; Refresh(); });
        practice_ = AddButton("练习构筑", Size(170, 44), Vec2(640, 256),
            [this]() { config_.practice = true; Refresh(); });
        build_hint_ = AddLabel("", 15, Vec2(640, 215), theme::kTextDim);

        AddLabel("种子", 20, Vec2(245, 163), theme::kText);
        auto* input_background = DrawNode::create();
        theme::DrawPanel(input_background, Rect(365, 141, 360, 44), 7,
                         theme::ToColor4F(Color3B(26, 29, 40)), theme::ToColor4F(theme::kTextDim));
        addChild(input_background);
        seed_ = ui::EditBox::create(Size(344, 40), std::string());
        if (seed_ == nullptr) return false;
        seed_->setPosition(Vec2(545, 163));
        seed_->setFont("Arial", 20);
        // 用单行文本允许粘贴，由 from_chars 严格检查十进制 uint64，不截断溢出输入。
        seed_->setInputMode(ui::EditBox::InputMode::SINGLE_LINE);
        seed_->setReturnType(ui::EditBox::KeyboardReturnType::DONE);
        seed_->setText(std::to_string(config_.seed).c_str());
        addChild(seed_);
        AddLabel("0～18446744073709551615", 15, Vec2(875, 163), theme::kTextDim);

        const char* result_text = "";
        switch (result)
        {
            case BossTestResult::Abandoned: result_text = "已退出战斗 · 可用相同配置重试"; break;
            case BossTestResult::Victory: result_text = "测试胜利 · 可用相同配置重试"; break;
            case BossTestResult::Defeat: result_text = "测试失败 · 可用相同配置重试"; break;
            case BossTestResult::None: break;
        }
        AddLabel(result_text, 16, Vec2(640, 108), theme::kGold);
        AddButton("返回主菜单", Size(200, 52), Vec2(505, 56), [this]() {
            if (leaving_) return;
            leaving_ = true;
            SceneRouter::GoToMainMenu();
        });
        auto* start = AddButton("开始战斗", Size(200, 52), Vec2(775, 56), [this]() { Start(); });
        start->SetAccent(true);
        Refresh();
        return true;
    }

private:
    Label* AddLabel(const std::string& text, float size, const Vec2& position, const Color3B& color)
    {
        auto* label = theme::MakeLabel(text, size, color);
        label->setPosition(position);
        addChild(label);
        return label;
    }

    FlatButton* AddButton(const std::string& text, const Size& size, const Vec2& position,
                          const std::function<void()>& click)
    {
        auto* button = FlatButton::Create(text, size, click);
        button->SetFontSize(19);
        button->setPosition(position);
        addChild(button);
        return button;
    }

    void Refresh()
    {
        const auto& bosses = cts::content::StageBosses();
        std::string hint = "最终巨龙有两条生命；击破第一条后，战斗仍会继续。";
        for (std::size_t i = 0; i < bosses.size(); ++i)
        {
            const bool selected = config_.boss == bosses[i].boss;
            boss_buttons_[i]->SetAccent(selected);
            if (selected) hint = bosses[i].hint;
        }
        boss_buttons_.back()->SetAccent(!config_.boss);
        hint_->setString(hint);
        const auto& heroes = cts::content::Characters();
        for (std::size_t i = 0; i < heroes.size(); ++i)
        {
            character_buttons_[i]->SetAccent(config_.character == heroes[i].id);
        }
        original_->SetAccent(!config_.practice);
        practice_->SetAccent(config_.practice);
        if (!config_.practice)
        {
            build_hint_->setString("正式初始牌组、生命与起始遗物；不配发药水。");
        }
        else
        {
            const char* potion = config_.character == cts::content::kIroncladCharacter ? "鲜血药水"
                : config_.character == cts::content::kSilentCharacter ? "毒药水" : "无可用药水";
            build_hint_->setString(std::string("起始牌全升级 + 3 张已发布职业牌+，最大生命 +60，") + potion + "。");
        }
    }

    void Start()
    {
        if (leaving_) return;
        const std::string seed = seed_->getText();
        std::uint64_t value = 0;
        const auto end = seed.data() + seed.size();
        const auto parsed = std::from_chars(seed.data(), end, value);
        if (parsed.ec != std::errc{} || parsed.ptr != end)
        {
            Toast::Show(this, "请输入有效的 64 位无符号整数种子");
            return;
        }
        config_.seed = value;
        leaving_ = SceneRouter::GoToBossTestBattle(config_);
        if (!leaving_) Toast::Show(this, "无法启动：请检查该构筑和遭遇的正式内容");
    }

    BossTestConfig config_;
    std::array<FlatButton*, 7> boss_buttons_{};
    std::array<FlatButton*, 3> character_buttons_{};
    FlatButton* original_ = nullptr;
    FlatButton* practice_ = nullptr;
    ui::EditBox* seed_ = nullptr;
    Label* hint_ = nullptr;
    Label* build_hint_ = nullptr;
    bool leaving_ = false;
};

}  // namespace

Scene* CreateBossTestScene(const BossTestConfig& config, BossTestResult result)
{
    auto* layer = new (std::nothrow) BossTestLayer();
    if (layer == nullptr || !layer->Init(config, result))
    {
        CC_SAFE_DELETE(layer);
        return nullptr;
    }
    layer->autorelease();
    auto* scene = Scene::create();
    scene->addChild(layer);
    return scene;
}

}  // namespace cocosthespire
