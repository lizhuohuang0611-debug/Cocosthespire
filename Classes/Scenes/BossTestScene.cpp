/***************************************************************************
  文件名称：BossTestScene.cpp
  功    能：实现组织首领测试配置和结果显示。
  调用关系：由游戏场景模块编译，主要使用 Scenes、MusicManager、Constants 中的声明。
  说    明：本文件属于游戏场景模块，负责组织首领测试配置和结果显示。
 ***************************************************************************/
#include "Scenes/Scenes.h"

#include <array>
#include <charconv>
#include <string>
#include <vector>

#include "Audio/MusicManager.h"
#include "Common/Constants.h"
#include "Common/SceneRouter.h"
#include "Content/CardCatalog.h"
#include "UI/CustomDeckBuilder.h"
#include "UI/Theme.h"
#include "UI/Toast.h"
#include "ui/UIEditBox/UIEditBox.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

/***************************************************************************
  类型名称：BossTestLayer
  功    能：组织组织首领测试配置和结果显示所需的界面和事件处理。
  说    明：继承 Cocos2d-x 的 Layer，通过场景树管理子节点。
 ***************************************************************************/
class BossTestLayer : public Layer {
 public:
  /***************************************************************************
    函数名称：Init
    功    能：初始化首领测试图层的界面节点和交互状态。
    输入参数：config：本次操作的配置；result：上一步的处理结果。
    返 回 值：初始化成功时为 true，否则为 false。
    说    明：处理过程中调用 Layer::init、theme::AddBackground、MusicManager::Get。
   ***************************************************************************/
  bool Init(const BossTestConfig& config, BossTestResult result) {
    if (!Layer::init()) return false;
    config_ = config;
    theme::AddBackground(this);
    MusicManager::Get().PlayMainMenu();

    AddLabel("全怪物测试", 42, Vec2(640, 668), theme::kGold);
    AddLabel("独立单机战斗 · 不使用冒险存档，不发放奖励", 18, Vec2(640, 622),
             theme::kTextDim);
    CreateMusicToggleButton(this, Vec2(kDesignWidth - 132.0f, 660.0f));
    BuildEncounterPages(config.encounter);
    hint_ = AddLabel("", 16, Vec2(640, 363), theme::kTextDim);

    AddLabel("角色", 20, Vec2(245, 313), theme::kText);
    const auto& characters = cts::content::Characters();
    for (std::size_t i = 0; i < characters.size(); ++i) {
      const auto hero = characters[i].id;
      character_buttons_[i] =
          AddButton(std::string(characters[i].name), Size(170, 44),
                    Vec2(450.0f + 190.0f * i, 313), [this, hero]() {
                      config_.character = hero;
                      Refresh();
                    });
    }

    AddLabel("构筑", 20, Vec2(245, 256), theme::kText);
    original_ = AddButton("原始构筑", Size(170, 44), Vec2(450, 256), [this]() {
      config_.practice = false;
      config_.custom = false;
      Refresh();
    });
    practice_ = AddButton("练习构筑", Size(170, 44), Vec2(640, 256), [this]() {
      config_.practice = true;
      config_.custom = false;
      Refresh();
    });
    custom_ = AddButton("自定义构筑", Size(170, 44), Vec2(830, 256),
                        [this]() { SelectCustomBuild(); });
    edit_deck_ = AddButton("编辑卡组", Size(170, 44), Vec2(1020, 256),
                           [this]() { EditCustomDeck(); });
    build_hint_ = AddLabel("", 15, Vec2(640, 215), theme::kTextDim);

    AddLabel("种子", 20, Vec2(245, 163), theme::kText);
    auto* input_background = DrawNode::create();
    theme::DrawPanel(input_background, Rect(365, 141, 360, 44), 7,
                     theme::ToColor4F(Color3B(26, 29, 40)),
                     theme::ToColor4F(theme::kTextDim));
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
    switch (result) {
      case BossTestResult::Abandoned:
        result_text = "已退出战斗 · 可用相同配置重试";
        break;
      case BossTestResult::Victory:
        result_text = "测试胜利 · 可用相同配置重试";
        break;
      case BossTestResult::Defeat:
        result_text = "测试失败 · 可用相同配置重试";
        break;
      case BossTestResult::None:
        break;
    }
    AddLabel(result_text, 16, Vec2(640, 108), theme::kGold);
    AddButton("返回主菜单", Size(200, 52), Vec2(505, 56), [this]() {
      if (leaving_) return;
      leaving_ = true;
      SceneRouter::GoToMainMenu();
    });
    auto* start = AddButton("开始战斗", Size(200, 52), Vec2(775, 56),
                            [this]() { Start(); });
    start->SetAccent(true);
    Refresh();
    return true;
  }

 private:
  /***************************************************************************
    函数名称：AddLabel
    功    能：计算标签中的添加标签。
    输入参数：text：待处理的文本；size：本次处理的大小；position：目标位置；color：显示颜色。
    返 回 值：标签指针。
    说    明：处理过程中调用 theme::MakeLabel、label->setPosition、addChild。
   ***************************************************************************/
  Label* AddLabel(const std::string& text, float size, const Vec2& position,
                  const Color3B& color) {
    auto* label = theme::MakeLabel(text, size, color);
    label->setPosition(position);
    addChild(label);
    return label;
  }

  /***************************************************************************
    函数名称：AddButton
    功    能：计算扁平按钮中的添加按钮。
    输入参数：text：待处理的文本；size：本次处理的大小；position：目标位置；click：点击事件；
              parent：容纳控件的父节点，默认为 nullptr。
    返 回 值：扁平按钮指针。
    说    明：处理过程中调用 FlatButton::Create、button->SetFontSize、button->setPosition。
   ***************************************************************************/
  FlatButton* AddButton(const std::string& text, const Size& size,
                        const Vec2& position,
                        const std::function<void()>& click,
                        Node* parent = nullptr) {
    auto* button = FlatButton::Create(text, size, click);
    button->SetFontSize(19);
    button->setPosition(position);
    (parent ? parent : this)->addChild(button);
    return button;
  }

  /***************************************************************************
    类型名称：EncounterOption
    功    能：保存遭遇选项相关的遭遇、提示。
    说    明：包含 encounter、hint 字段。
   ***************************************************************************/
  struct EncounterOption {
    cts::content::BattleEncounter encounter;
    FlatButton* button;
    std::string hint;
  };

  /***************************************************************************
    函数名称：AddEncounter
    功    能：添加遭遇。
    输入参数：page：当前页号；encounter：遭遇配置；title：标题文本；hint：提示；
              size：本次处理的大小；position：目标位置。
    返 回 值：无。
    说    明：处理过程中调用 AddButton、button->SetFontSize。
   ***************************************************************************/
  void AddEncounter(std::size_t page,
                    const cts::content::BattleEncounter& encounter,
                    const std::string& title, std::string hint,
                    const Size& size, const Vec2& position) {
    auto& options = options_[page];
    const auto index = options.size();
    auto* button = AddButton(
        title, size, position,
        [this, page, index]() {
          selected_[page] = index;
          Refresh();
        },
        pages_[page]);
    button->SetFontSize(17);
    options.push_back({encounter, button, std::move(hint)});
  }

  /***************************************************************************
    函数名称：BuildEncounterPages
    功    能：组装遭遇分页区域的控件。
    输入参数：initial：初始状态。
    返 回 值：无。
    说    明：处理过程中调用 AddButton、Size、Vec2。
   ***************************************************************************/
  void BuildEncounterPages(const cts::content::BattleEncounter& initial) {
    using namespace cts::content;
    constexpr std::size_t boss_page = 3;
    const std::array<const char*, 4> titles{"第 1 阶段", "第 2 阶段",
                                            "第 3 阶段", "Boss"};
    for (std::size_t page = 0; page < pages_.size(); ++page) {
      tabs_[page] =
          AddButton(titles[page], Size(214, 40),
                    Vec2(295.0f + 230.0f * page, 575), [this, page]() {
                      page_ = page;
                      Refresh();
                    });
      pages_[page] = Node::create();
      addChild(pages_[page]);
    }
    const auto* initial_group = std::get_if<EncounterGroup>(&initial);
    const auto* initial_monster =
        initial_group ? FindMonsterEncounter(*initial_group) : nullptr;
    const auto* initial_boss = std::get_if<StageBoss>(&initial);
    const std::array<EncounterPool, 3> pools{
        EncounterPool::Weak, EncounterPool::Strong, EncounterPool::Elite};
    const std::array<const char*, 3> rows{"弱敌", "强敌", "精英"};
    for (std::size_t page = 0; page < boss_page; ++page) {
      for (std::size_t row = 0; row < pools.size(); ++row) {
        const float y = 522.0f - 54.0f * row;
        auto* label = theme::MakeLabel(rows[row], 18, theme::kText);
        label->setPosition(101, y);
        pages_[page]->addChild(label);
        std::size_t column = 0;
        for (const auto& entry : MonsterEncounters()) {
          if (entry.key.stage != static_cast<int>(page + 1) ||
              entry.key.pool != pools[row])
            continue;
          if (&entry == initial_monster) {
            page_ = page;
            selected_[page] = options_[page].size();
          }
          std::string hint = "阵容（从左到右）：";
          const auto lineup = ResolveEncounter(entry.key, 1);
          if (lineup) {
            for (std::size_t i = 0; i < lineup->size(); ++i) {
              if (i != 0) hint += " · ";
              if (const auto* info = MonsterForDefinition((*lineup)[i]))
                hint += info->name;
            }
          }
          AddEncounter(page, entry.key,
                       std::string(entry.tag) + " · " + std::string(entry.name),
                       std::move(hint), Size(244, 44),
                       Vec2(274.0f + 252.0f * column++, y));
        }
      }
    }
    const auto& bosses = StageBosses();
    for (std::size_t i = 0; i < bosses.size(); ++i) {
      const auto& entry = bosses[i];
      if (initial_boss && *initial_boss == entry.boss) {
        page_ = boss_page;
        selected_[boss_page] = i;
      }
      const std::string title =
          "B0" + std::to_string(static_cast<unsigned>(entry.boss)) + " · " +
          std::string(entry.name);
      AddEncounter(boss_page, entry.boss, title, std::string(entry.hint),
                   Size(250, 44),
                   Vec2(370.0f + 270.0f * (i % 3), 522.0f - 54.0f * (i / 3)));
    }
    if (std::holds_alternative<DragonEncounter>(initial)) {
      page_ = boss_page;
      selected_[boss_page] = options_[boss_page].size();
    }
    AddEncounter(boss_page, DragonEncounter{}, "B07 · 贪婪之龙",
                 "最终巨龙有两条生命；击破第一条后，战斗仍会继续。",
                 Size(250, 44), Vec2(640, 414));
  }

  /***************************************************************************
    函数名称：SelectCustomBuild
    功    能：选择自定义构建。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 cts::content::FindCharacterInfo、cts::content::StarterDeck、Refresh。
   ***************************************************************************/
  void SelectCustomBuild() {
    if (!config_.custom) {
      config_.custom = true;
      config_.practice = false;
      if (config_.custom_deck.empty()) {
        if (const auto* hero =
                cts::content::FindCharacterInfo(config_.character)) {
          config_.custom_deck = cts::content::StarterDeck(hero->pool);
        }
      }
    }
    Refresh();
  }

  /***************************************************************************
    函数名称：EditCustomDeck
    功    能：编辑自定义牌组。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 cts::content::FindCharacterInfo、cts::content::StarterDeck、Refresh。
   ***************************************************************************/
  void EditCustomDeck() {
    if (!config_.custom) {
      config_.custom = true;
      config_.practice = false;
      if (config_.custom_deck.empty()) {
        if (const auto* hero =
                cts::content::FindCharacterInfo(config_.character)) {
          config_.custom_deck = cts::content::StarterDeck(hero->pool);
        }
      }
    }
    Refresh();
    OpenDeckBuilder();
  }

  /***************************************************************************
    函数名称：OpenDeckBuilder
    功    能：打开牌组构建器。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 cts::content::FindCharacterInfo、seed_->setVisible、CreateCustomDeckBuilder。
   ***************************************************************************/
  void OpenDeckBuilder() {
    if (builder_ != nullptr) {
      return;
    }
    const auto* hero = cts::content::FindCharacterInfo(config_.character);
    if (hero == nullptr) {
      return;
    }
    if (seed_ != nullptr) {
      seed_->setVisible(false);
    }
    builder_ = CreateCustomDeckBuilder(
        config_.custom_deck, cts::content::StarterDeck(hero->pool), [this]() {
          builder_ = nullptr;
          if (seed_ != nullptr) {
            seed_->setVisible(true);
          }
          Refresh();
        });
    if (builder_ != nullptr) {
      builder_->setLocalZOrder(6000);
      addChild(builder_);
    } else if (seed_ != nullptr) {
      seed_->setVisible(true);
    }
  }

  /***************************************************************************
    函数名称：Refresh
    功    能：更新的显示状态。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 hint_->setString、cts::content::Characters、original_->SetAccent。
   ***************************************************************************/
  void Refresh() {
    for (std::size_t page = 0; page < options_.size(); ++page) {
      const bool visible = page == page_;
      tabs_[page]->SetAccent(visible);
      pages_[page]->setVisible(visible);
      for (std::size_t i = 0; i < options_[page].size(); ++i) {
        options_[page][i].button->SetAccent(visible && i == selected_[page]);
      }
    }
    const auto& option = options_[page_][selected_[page_]];
    config_.encounter = option.encounter;
    hint_->setString(option.hint);
    const auto& heroes = cts::content::Characters();
    for (std::size_t i = 0; i < heroes.size(); ++i) {
      character_buttons_[i]->SetAccent(config_.character == heroes[i].id);
    }
    original_->SetAccent(!config_.practice && !config_.custom);
    practice_->SetAccent(config_.practice && !config_.custom);
    custom_->SetAccent(config_.custom);
    edit_deck_->SetAccent(config_.custom);
    if (config_.custom) {
      if (config_.custom_deck.empty()) {
        build_hint_->setString("自定义卡组为空，请点击「编辑卡组」加入卡牌。");
      } else {
        build_hint_->setString("自定义卡组：" +
                               std::to_string(config_.custom_deck.size()) +
                               " 张（最多 " + std::to_string(kCustomDeckLimit) +
                               " 张）；基础生命与起始遗物，不配发药水。");
      }
    } else if (!config_.practice) {
      build_hint_->setString("正式初始牌组、生命与起始遗物；不配发药水。");
    } else {
      const char* potion =
          config_.character == cts::content::kIroncladCharacter ? "鲜血药水"
          : config_.character == cts::content::kSilentCharacter ? "毒药水"
                                                                : "专注酊剂";
      build_hint_->setString(
          std::string("起始牌全升级 + 3 张已发布职业牌+，最大生命 +60，") +
          potion + "。");
    }
  }

  /***************************************************************************
    函数名称：Start
    功    能：按当前配置启动首领测试。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Toast::Show、seed_->getText、SceneRouter::GoToBossTestBattle。
   ***************************************************************************/
  void Start() {
    if (leaving_) return;
    if (config_.custom && config_.custom_deck.empty()) {
      Toast::Show(this, "自定义卡组不能为空，请点击「编辑卡组」加入卡牌");
      return;
    }
    if (config_.custom && config_.custom_deck.size() >
                              static_cast<std::size_t>(kCustomDeckLimit)) {
      Toast::Show(this, "自定义卡组超过上限，请减少卡牌");
      return;
    }
    const std::string seed = seed_->getText();
    std::uint64_t value = 0;
    const auto end = seed.data() + seed.size();
    const auto parsed = std::from_chars(seed.data(), end, value);
    if (parsed.ec != std::errc{} || parsed.ptr != end) {
      Toast::Show(this, "请输入有效的 64 位无符号整数种子");
      return;
    }
    config_.seed = value;
    leaving_ = SceneRouter::GoToBossTestBattle(config_);
    if (!leaving_) Toast::Show(this, "无法启动：请检查该构筑和遭遇的正式内容");
  }

  BossTestConfig config_;
  std::array<Node*, 4> pages_{};
  std::array<FlatButton*, 4> tabs_{};
  std::array<std::vector<EncounterOption>, 4> options_;
  std::array<std::size_t, 4> selected_{};
  std::size_t page_ = 0;
  std::array<FlatButton*, 3> character_buttons_{};
  FlatButton* original_ = nullptr;
  FlatButton* practice_ = nullptr;
  FlatButton* custom_ = nullptr;
  FlatButton* edit_deck_ = nullptr;
  Node* builder_ = nullptr;
  ui::EditBox* seed_ = nullptr;
  Label* hint_ = nullptr;
  Label* build_hint_ = nullptr;
  bool leaving_ = false;
};

}  // namespace

/***************************************************************************
  函数名称：CreateBossTestScene
  功    能：创建首领测试场景。
  输入参数：config：本次操作的配置；result：上一步的处理结果。
  返 回 值：创建的首领测试场景节点指针，失败时返回 nullptr。
  说    明：由场景树管理节点的生命周期。
 ***************************************************************************/
Scene* CreateBossTestScene(const BossTestConfig& config,
                           BossTestResult result) {
  auto* layer = new (std::nothrow) BossTestLayer();
  if (layer == nullptr || !layer->Init(config, result)) {
    CC_SAFE_DELETE(layer);
    return nullptr;
  }
  layer->autorelease();
  auto* scene = Scene::create();
  scene->addChild(layer);
  return scene;
}

}  // namespace cocosthespire
