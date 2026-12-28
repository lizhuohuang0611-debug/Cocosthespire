/***************************************************************************
  文件名称：CardReceipt.h
  功    能：声明用于组织卡牌奖励领取和显示记录的接口和数据类型。
  调用关系：CharacterSelectScene、MapScene、OnlineMapScene 引用本文件的声明，
            主要使用 Constants、CardView、Theme 中的声明。
  说    明：使用 Constants、CardView 定义的类型表达界面控件数据。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_UI_CARD_RECEIPT_H_
#define COCOSTHESPIRE_UI_CARD_RECEIPT_H_

#include <algorithm>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Common/Constants.h"
#include "UI/CardView.h"
#include "UI/Theme.h"

namespace cocosthespire {

/***************************************************************************
  类型名称：CardReceiptEntry
  功    能：保存牌回执条目相关的已提交、上一。
  说    明：包含 committed、previous 字段。
 ***************************************************************************/
struct CardReceiptEntry {
  CardData committed;
  std::optional<CardData> previous;
};

namespace card_receipt_detail {

/***************************************************************************
  函数名称：ShowPage
  功    能：计算cocos2d节点中的显示页面。
  输入参数：parent：容纳控件的父节点；entries：待登记的条目；count：本次处理的数量；title：标题文本；
            on_closed：关闭后调用的回调；page_label：页面标签，默认为 {}；
            on_previous：处理上一，默认为 {}；on_next：处理下一项，默认为 {}。
  返 回 值：cocos2d节点指针，未找到时返回 nullptr。
  说    明：处理过程中调用 Node::create、DrawNode::create、veil->drawSolidRect。
 ***************************************************************************/
inline cocos2d::Node* ShowPage(cocos2d::Node* parent,
                               const CardReceiptEntry* entries,
                               std::size_t count, const std::string& title,
                               const std::function<void()>& on_closed,
                               const std::string& page_label = {},
                               const std::function<void()>& on_previous = {},
                               const std::function<void()>& on_next = {}) {
  using namespace cocos2d;
  const bool multiple = count > 1;
  const bool paged = !page_label.empty();
  const float center_x = kDesignWidth * 0.5f;
  const float half_width = multiple || paged     ? 604.0f
                           : entries[0].previous ? 330.0f
                                                 : 224.0f;
  auto* receipt = Node::create();
  auto* veil = DrawNode::create();
  veil->drawSolidRect(Vec2::ZERO, Vec2(kDesignWidth, kDesignHeight),
                      Color4F(0, 0, 0, 0.66f));
  receipt->addChild(veil);
  auto* swallow = EventListenerTouchOneByOne::create();
  swallow->setSwallowTouches(true);
  swallow->onTouchBegan = [receipt](Touch*, Event*) {
    return receipt->isVisible();
  };
  veil->getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow,
                                                                     veil);

  auto* panel = DrawNode::create();
  theme::DrawPanel(
      panel, Rect(center_x - half_width, 92.0f, 2.0f * half_width, 536.0f),
      12.0f, theme::ToColor4F(Color3B(24, 27, 37), 0.98f),
      theme::ToColor4F(theme::kGold, 0.72f));
  receipt->addChild(panel, 1);
  auto* heading = theme::MakeLabel(title, 26.0f, theme::kGold);
  heading->setPosition(center_x, 582.0f);
  receipt->addChild(heading, 1);
  if (paged) {
    auto* label = theme::MakeLabel(page_label, 15.0f, theme::kTextDim);
    label->setPosition(center_x, 546.0f);
    receipt->addChild(label, 1);
  }

  const bool has_pairs = std::any_of(
      entries, entries + count,
      [](const CardReceiptEntry& entry) { return entry.previous.has_value(); });
  const float spacing = has_pairs ? 390.0f : 276.0f;
  const float scale = !multiple ? 1.65f : has_pairs ? 1.1f : 1.5f;
  for (std::size_t i = 0; i < count; ++i) {
    const auto& entry = entries[i];
    auto* card = CardView::Create(ToCardViewData(entry.committed));
    auto* before = entry.previous
                       ? CardView::Create(ToCardViewData(*entry.previous))
                       : nullptr;
    if (card == nullptr || (entry.previous && before == nullptr)) {
      return nullptr;
    }
    const float x =
        center_x + (static_cast<float>(i) - (count - 1) * 0.5f) * spacing;
    const float offset = before == nullptr ? 0.0f : multiple ? 100.0f : 152.0f;
    card->setPosition(x + offset, 369.0f);
    card->setScale(scale);
    receipt->addChild(card, 1);
    if (before != nullptr) {
      before->setPosition(x - offset, 369.0f);
      before->setScale(scale);
      receipt->addChild(before, 1);
      auto* arrow =
          theme::MakeLabel("→", multiple ? 18.0f : 28.0f, theme::kGold);
      arrow->setPosition(x, 369.0f);
      receipt->addChild(arrow, 1);
    }
  }

  const auto add_button = [receipt](const char* text, float x, bool accent,
                                    const std::function<void()>& action) {
    auto* button =
        FlatButton::Create(text, Size(184.0f, 48.0f), [receipt, action]() {
          // 按钮的触摸处理器在返回前仍持有此回调。
          receipt->setVisible(false);
          receipt->runAction(RemoveSelf::create());
          action();
        });
    button->SetAccent(accent);
    button->setPosition(x, 142.0f);
    receipt->addChild(button, 2);
  };
  add_button(on_next ? "跳过余下并继续" : "继续",
             center_x + (paged ? 210.0f : 0.0f), !on_next, on_closed);
  if (on_previous) add_button("上一页", center_x - 210.0f, false, on_previous);
  if (on_next) add_button("下一页", center_x, true, on_next);
  parent->addChild(receipt, 100);
  return receipt;
}

/***************************************************************************
  类型名称：Batch
  功    能：保存批次相关的标题、条目、处理关闭。
  说    明：包含 title、entries、on_closed、page_size 字段。
 ***************************************************************************/
struct Batch {
  cocos2d::Node* parent;
  std::string title;
  std::vector<CardReceiptEntry> entries;
  std::function<void()> on_closed;
  std::size_t page_size;
};

/***************************************************************************
  函数名称：OpenBatchPage
  功    能：打开批次页面。
  输入参数：batch：批次；page：当前页号。
  返 回 值：无。
  说    明：处理过程中调用 ShowPage、batch->on_closed。
 ***************************************************************************/
inline void OpenBatchPage(const std::shared_ptr<const Batch>& batch,
                          std::size_t page) {
  const std::size_t pages =
      (batch->entries.size() + batch->page_size - 1) / batch->page_size;
  const std::size_t first = page * batch->page_size;
  const std::size_t count =
      std::min(batch->page_size, batch->entries.size() - first);
  std::function<void()> previous;
  std::function<void()> next;
  if (page > 0) previous = [batch, page]() { OpenBatchPage(batch, page - 1); };
  if (page + 1 < pages)
    next = [batch, page]() { OpenBatchPage(batch, page + 1); };
  const auto label = pages > 1
                         ? "第 " + std::to_string(page + 1) + " / " +
                               std::to_string(pages) + " 页 · 共 " +
                               std::to_string(batch->entries.size()) + " 张"
                         : "";
  if (ShowPage(batch->parent, batch->entries.data() + first, count,
               batch->title, batch->on_closed, label, previous,
               next) == nullptr) {
    batch->on_closed();
  }
}

}  // namespace card_receipt_detail

// 展示最终写入永久牌组的形态，可能与最初候选不同。
/***************************************************************************
  函数名称：ShowCardReceipt
  功    能：显示牌回执。
  输入参数：parent：容纳控件的父节点；committed：已提交；title：标题文本；
            on_closed：关闭后调用的回调；previous：上一，默认为 nullptr。
  返 回 值：cocos2d节点指针。
  说    明：处理过程中调用 card_receipt_detail::ShowPage。
 ***************************************************************************/
inline cocos2d::Node* ShowCardReceipt(cocos2d::Node* parent,
                                      const CardData& committed,
                                      const char* title,
                                      const std::function<void()>& on_closed,
                                      const CardData* previous = nullptr) {
  const CardReceiptEntry entry{
      committed,
      previous != nullptr ? std::optional<CardData>(*previous) : std::nullopt};
  return card_receipt_detail::ShowPage(parent, &entry, 1, title, on_closed);
}

/***************************************************************************
  函数名称：ShowCardReceipts
  功    能：显示牌回执。
  输入参数：parent：容纳控件的父节点；entries：待登记的条目；title：标题文本；
            on_closed：关闭后调用的回调。
  返 回 值：无。
  说    明：处理过程中调用 on_closed、card_receipt_detail::OpenBatchPage。
 ***************************************************************************/
inline void ShowCardReceipts(cocos2d::Node* parent,
                             std::vector<CardReceiptEntry> entries,
                             std::string title,
                             const std::function<void()>& on_closed) {
  if (entries.empty()) {
    on_closed();
    return;
  }
  const bool pairs = std::any_of(
      entries.begin(), entries.end(),
      [](const CardReceiptEntry& entry) { return entry.previous.has_value(); });
  card_receipt_detail::OpenBatchPage(
      std::make_shared<card_receipt_detail::Batch>(card_receipt_detail::Batch{
          parent, std::move(title), std::move(entries), on_closed,
          pairs ? 3u : 4u}),
      0);
}

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_UI_CARD_RECEIPT_H_
