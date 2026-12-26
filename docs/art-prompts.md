# 尖塔回响美术资源

使用 GPT Image 生成，成品在 `Resources/Art/`。角色名、数值和交互说明在运行时用[霞鹜文楷](https://github.com/lxgw/LxgwWenKai)排版，字体许可见同目录 OFL.txt。

卡牌以定义 ID 对应 `Classes/UI/ArtCatalog.h` 中的图格。普通图集每张 5 列 5 行，另有一张 3 列 2 行的合作牌图集。怪物攻击图按同序号的待机图编辑，格子顺序必须一致。替换图集时请核对 `ArtRegions.h` 中的裁切区域和 `BattleArt.h` 中的角色姿势坐标。

## 生成提示词

### actors.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Square transparent combat sprite atlas. EXACTLY 3 columns 3 rows equal square cells. Rows represent three separate heroes, columns three poses of SAME hero, facing RIGHT ready stance, dynamic attacking to right, guarding. Whole bodies including boots and weapons fit inside each cell with clear transparent gutters. No floor. Row order 1 adult female sun knight short white bob amber eyes garnet scarf black plate gold sun pauldrons cracked gold greatsword, 2 adult dark-skinned female alchemist hunter long mint braids emerald feather mantle jade sickles, 3 male wandering duelist long tied black hair violet haori white camellias curved sword.

### arena.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. 16:9 landscape hand painted battle stage background, enormous moonlit ruined gothic observatory high in the clouds, distant inverted cathedral island eclipsing a pale gold sun, flocks of red swallows, broken pillars framing edges, empty horizontal flat dark blue slate floor extending full width starts at middle of image. Clear space for fighters. No people.

### cards0.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Portrait 3:4 atlas EXACTLY 5 columns x 5 rows of 25 DISTINCT vertical trading card illustrations. Perfect even grid edge to edge, ZERO borders, NO UI. Center each action. Strong bold closeup vignettes with dramatic motion and diverse angles, symbols, weapons, animals. 1 adult female sun knight short white bob amber eyes garnet scarf black plate gold sun pauldrons cracked gold greatsword, 2 adult dark-skinned female alchemist hunter long mint braids emerald feather mantle jade sickles, 3 male wandering duelist long tied black hair violet haori white camellias curved sword. Illustrate in this order, fill any spare cells with magical artifacts. NEVER print names.
Row 1: red knight 打击 | red knight 防御 | red knight 痛击 | red knight 愤怒 | red knight 全身撞击
Row 2: red knight 突破 | red knight 余烬 | red knight 头槌 | red knight 铁斩波 | red knight 熔融之拳
Row 3: red knight 完美打击 | red knight 剑柄打击 | red knight 预备打击 | red knight 飞剑回旋镖 | red knight 闪电霹雳
Row 4: red knight 双重打击 | red knight 武装 | red knight 血墙 | red knight 破灭 | red knight 耸肩无视
Row 5: red knight 挑衅 | red knight 战栗 | red knight 坚毅 | red knight 灰烬打击 | red knight 重锤

### cards1.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Portrait 3:4 atlas EXACTLY 5 columns x 5 rows of 25 DISTINCT vertical trading card illustrations. Perfect even grid edge to edge, ZERO borders, NO UI. Center each action. Strong bold closeup vignettes with dramatic motion and diverse angles, symbols, weapons, animals. 1 adult female sun knight short white bob amber eyes garnet scarf black plate gold sun pauldrons cracked gold greatsword, 2 adult dark-skinned female alchemist hunter long mint braids emerald feather mantle jade sickles, 3 male wandering duelist long tied black hair violet haori white camellias curved sword. Illustrate in this order, fill any spare cells with magical artifacts. NEVER print names.
Row 1: red knight 欺凌 | red knight 拆卸 | red knight 与我一战！ | red knight 御血术 | red knight 彼岸咆哮
Row 2: red knight 劫掠 | red knight 暴走 | red knight 怨恨 | red knight 踩踏 | red knight 无情猛攻
Row 3: red knight 上勾拳 | red knight 旋风斩 | red knight 战斗专注 | red knight 放血 | red knight 燃烧契约
Row 4: red knight 巨像 | red knight 战鼓 | red knight 邪眼 | red knight 跃跃欲试 | red knight 火焰屏障
Row 5: red knight 被遗忘的仪式 | red knight 地狱之刃 | red knight 狂怒 | red knight 重振精神 | red knight 残酷

### cards2.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Portrait 3:4 atlas EXACTLY 5 columns x 5 rows of 25 DISTINCT vertical trading card illustrations. Perfect even grid edge to edge, ZERO borders, NO UI. Center each action. Strong bold closeup vignettes with dramatic motion and diverse angles, symbols, weapons, animals. 1 adult female sun knight short white bob amber eyes garnet scarf black plate gold sun pauldrons cracked gold greatsword, 2 adult dark-skinned female alchemist hunter long mint braids emerald feather mantle jade sickles, 3 male wandering duelist long tied black hair violet haori white camellias curved sword. Illustrate in this order, fill any spare cells with magical artifacts. NEVER print names.
Row 1: red knight 无惧疼痛 | red knight 狱火 | red knight 燃烧 | red knight 杂耍 | red knight 撕裂
Row 2: red knight 惊逃 | red knight 岩石铠甲 | red knight 凶恶 | red knight 焚烧 | red knight 狂宴
Row 3: red knight 恶魔之焰 | red knight 凌虐 | red knight 契约终结 | red knight 扯碎 | red knight 痛殴
Row 4: red knight 烙印 | red knight 倾泻 | red knight 主宰 | red knight 岿然不动 | red knight 时候未到
Row 5: red knight 祭品 | red knight 连环拳 | red knight 原始力量 | red knight 添柴 | red knight 好勇斗狠

### cards3.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Portrait 3:4 atlas EXACTLY 5 columns x 5 rows of 25 DISTINCT vertical trading card illustrations. Perfect even grid edge to edge, ZERO borders, NO UI. Center each action. Strong bold closeup vignettes with dramatic motion and diverse angles, symbols, weapons, animals. 1 adult female sun knight short white bob amber eyes garnet scarf black plate gold sun pauldrons cracked gold greatsword, 2 adult dark-skinned female alchemist hunter long mint braids emerald feather mantle jade sickles, 3 male wandering duelist long tied black hair violet haori white camellias curved sword. Illustrate in this order, fill any spare cells with magical artifacts. NEVER print names.
Row 1: red knight 壁垒 | red knight 绯红披风 | red knight 黑暗之拥 | red knight 恶魔形态 | red knight 地狱狂徒
Row 2: red knight 势不可当 | red knight 薪火之源 | red knight 坚定不移 | red knight 午夜 | red knight 肉盾
Row 3: red knight 破击 | red knight 腐化 | jade huntress 打击 | jade huntress 防御 | jade huntress 中和
Row 4: jade huntress 生存者 | jade huntress 匕首雨 | jade huntress 投掷匕首 | jade huntress 翻越撑击 | jade huntress 先制打击
Row 5: jade huntress 带毒刺击 | jade huntress 猎杀者 | jade huntress 连续反弹 | jade huntress 切割 | jade huntress 突然一拳

### cards4.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Portrait 3:4 atlas EXACTLY 5 columns x 5 rows of 25 DISTINCT vertical trading card illustrations. Perfect even grid edge to edge, ZERO borders, NO UI. Center each action. Strong bold closeup vignettes with dramatic motion and diverse angles, symbols, weapons, animals. 1 adult female sun knight short white bob amber eyes garnet scarf black plate gold sun pauldrons cracked gold greatsword, 2 adult dark-skinned female alchemist hunter long mint braids emerald feather mantle jade sickles, 3 male wandering duelist long tied black hair violet haori white camellias curved sword. Illustrate in this order, fill any spare cells with magical artifacts. NEVER print names.
Row 1: jade huntress 预判 | jade huntress 后空翻 | jade huntress 刀刃之舞 | jade huntress 斗篷与匕首 | jade huntress 致命毒药
Row 2: jade huntress 偏折 | jade huntress 闪躲翻滚 | jade huntress 尖啸 | jade huntress 早有准备 | jade huntress 蛇咬
Row 3: jade huntress 触不可及 | jade huntress 背刺 | jade huntress 冲刺 | jade huntress 回响斩击 | jade huntress 终结技
Row 4: jade huntress 飞镖 | jade huntress 铭记死亡 | jade huntress 精密瞄准 | jade huntress 猛扑 | jade huntress 精确切击
Row 5: jade huntress 串刺 | jade huntress 紧勒 | jade huntress 杂技 | jade huntress 残影 | jade huntress 弹跳药瓶

### cards5.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Portrait 3:4 atlas EXACTLY 5 columns x 5 rows of 25 DISTINCT vertical trading card illustrations. Perfect even grid edge to edge, ZERO borders, NO UI. Center each action. Strong bold closeup vignettes with dramatic motion and diverse angles, symbols, weapons, animals. 1 adult female sun knight short white bob amber eyes garnet scarf black plate gold sun pauldrons cracked gold greatsword, 2 adult dark-skinned female alchemist hunter long mint braids emerald feather mantle jade sickles, 3 male wandering duelist long tied black hair violet haori white camellias curved sword. Illustrate in this order, fill any spare cells with magical artifacts. NEVER print names.
Row 1: jade huntress 咕嘟冒泡 | jade huntress 计算下注 | jade huntress 逃脱计划 | jade huntress 独门技术 | jade huntress 暴露
Row 2: jade huntress 手上技法 | jade huntress 迷雾 | jade huntress 隐秘匕首 | jade huntress 扫腿 | jade huntress 蜃景
Row 3: jade huntress 本能反应 | jade huntress 侧步 | jade huntress 战术大师 | jade huntress 袖里乾坤 | jade huntress 触媒
Row 4: jade huntress 精准 | jade huntress 灵动步法 | jade huntress 无尽刀刃 | jade huntress 毒雾 | jade huntress 幻影之刃
Row 5: jade huntress 速行者 | jade huntress 刺杀 | jade huntress 华丽收场 | jade huntress 谋杀 | jade huntress 狩猎

### cards6.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Portrait 3:4 atlas EXACTLY 5 columns x 5 rows of 25 DISTINCT vertical trading card illustrations. Perfect even grid edge to edge, ZERO borders, NO UI. Center each action. Strong bold closeup vignettes with dramatic motion and diverse angles, symbols, weapons, animals. 1 adult female sun knight short white bob amber eyes garnet scarf black plate gold sun pauldrons cracked gold greatsword, 2 adult dark-skinned female alchemist hunter long mint braids emerald feather mantle jade sickles, 3 male wandering duelist long tied black hair violet haori white camellias curved sword. Illustrate in this order, fill any spare cells with magical artifacts. NEVER print names.
Row 1: jade huntress 肾上腺素 | jade huntress 墨之刃 | jade huntress 子弹时间 | jade huntress 爆发 | jade huntress 腐蚀波
Row 2: jade huntress 刀刃陷阱 | jade huntress 萎靡 | jade huntress 夜魇 | jade huntress 毒性爆发 | jade huntress 融入暗影
Row 3: jade huntress 暗影步 | jade huntress 钢铁风暴 | jade huntress 磨蚀 | jade huntress 余像 | jade huntress 涂毒
Row 4: jade huntress 刀扇 | jade huntress 谋划专家 | jade huntress 群蛇形态 | jade huntress 必备工具 | jade huntress 跟踪
Row 5: jade huntress 计划妥当 | jade huntress 调制 | jade huntress 夹击 | jade huntress 压制 | jade huntress 幽魂形态

### cards7.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Portrait 3:4 atlas EXACTLY 5 columns x 5 rows of 25 DISTINCT vertical trading card illustrations. Perfect even grid edge to edge, ZERO borders, NO UI. Center each action. Strong bold closeup vignettes with dramatic motion and diverse angles, symbols, weapons, animals. 1 adult female sun knight short white bob amber eyes garnet scarf black plate gold sun pauldrons cracked gold greatsword, 2 adult dark-skinned female alchemist hunter long mint braids emerald feather mantle jade sickles, 3 male wandering duelist long tied black hair violet haori white camellias curved sword. Illustrate in this order, fill any spare cells with magical artifacts. NEVER print names.
Row 1: purple duelist 打击 | purple duelist 防御 | purple duelist 凝神 | purple duelist 预备 | purple duelist 袈裟斩
Row 2: purple duelist 斗笠切击 | purple duelist 二刀流 | purple duelist 突刺 | purple duelist 燕返 | purple duelist 突然一击
Row 3: purple duelist 醉剑术 | purple duelist 凝神打击 | purple duelist 连环斩击 | purple duelist 手腕打击 | purple duelist 招架
Row 4: purple duelist 调节气息 | purple duelist 见切 | purple duelist 讥讽 | purple duelist 调节步伐 | purple duelist 钝感
Row 5: purple duelist 斗笠格挡 | purple duelist 回气 | purple duelist 纳刀 | purple duelist 疾速 | purple duelist 舍身

### cards8.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Portrait 3:4 atlas EXACTLY 5 columns x 5 rows of 25 DISTINCT vertical trading card illustrations. Perfect even grid edge to edge, ZERO borders, NO UI. Center each action. Strong bold closeup vignettes with dramatic motion and diverse angles, symbols, weapons, animals. 1 adult female sun knight short white bob amber eyes garnet scarf black plate gold sun pauldrons cracked gold greatsword, 2 adult dark-skinned female alchemist hunter long mint braids emerald feather mantle jade sickles, 3 male wandering duelist long tied black hair violet haori white camellias curved sword. Illustrate in this order, fill any spare cells with magical artifacts. NEVER print names.
Row 1: purple duelist 钻心 | purple duelist 顺势打击 | purple duelist 威胁 | purple duelist 剑鞘打击 | purple duelist 击破
Row 2: purple duelist 落井下石 | purple duelist 撒盐 | purple duelist 醉生梦死 | purple duelist 居合 | purple duelist 不动心
Row 3: purple duelist 恢复 | purple duelist 相持 | purple duelist 红鲱鱼 | purple duelist 饮鸩止渴 | purple duelist 稳心
Row 4: purple duelist 识破 | purple duelist 预演 | purple duelist 头脑风暴 | purple duelist 随机应变 | purple duelist 畅饮
Row 5: purple duelist 节律 | purple duelist 遗忘 | purple duelist 聚神 | purple duelist 似曾相识 | purple duelist 化神为盾

### cards9.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Portrait 3:4 atlas EXACTLY 5 columns x 5 rows of 25 DISTINCT vertical trading card illustrations. Perfect even grid edge to edge, ZERO borders, NO UI. Center each action. Strong bold closeup vignettes with dramatic motion and diverse angles, symbols, weapons, animals. 1 adult female sun knight short white bob amber eyes garnet scarf black plate gold sun pauldrons cracked gold greatsword, 2 adult dark-skinned female alchemist hunter long mint braids emerald feather mantle jade sickles, 3 male wandering duelist long tied black hair violet haori white camellias curved sword. Illustrate in this order, fill any spare cells with magical artifacts. NEVER print names.
Row 1: purple duelist 真假难辨 | purple duelist 势如破竹 | purple duelist 一闪 | purple duelist 劈砍风暴 | purple duelist 聚神为力
Row 2: purple duelist 黎明 | purple duelist 灵光一现 | purple duelist 佳酿 | purple duelist 心流 | purple duelist 目中无人
Row 3: purple duelist 无我形态 | purple duelist 渐入佳境 | purple duelist 一醉方休 | purple duelist 佯攻 | silver 黑暗镣铐
Row 4: silver 发现 | silver 闪亮登场 | silver 妙计 | silver 亮剑 | silver 急躁
Row 5: silver 花样百出 | silver 心灵震慑 | silver 应急按钮 | silver 净化 | silver 神气制胜

### cards10.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Portrait 3:4 atlas EXACTLY 5 columns x 5 rows of 25 DISTINCT vertical trading card illustrations. Perfect even grid edge to edge, ZERO borders, NO UI. Center each action. Strong bold closeup vignettes with dramatic motion and diverse angles, symbols, weapons, animals. 1 adult female sun knight short white bob amber eyes garnet scarf black plate gold sun pauldrons cracked gold greatsword, 2 adult dark-skinned female alchemist hunter long mint braids emerald feather mantle jade sickles, 3 male wandering duelist long tied black hair violet haori white camellias curved sword. Illustrate in this order, fill any spare cells with magical artifacts. NEVER print names.
Row 1: silver 炸弹 | silver 深谋远虑 | silver 致盲 | silver 深呼吸 | silver 开悟
Row 2: silver 预谋 | silver 优秀直觉 | silver 疯狂 | silver 迅捷打击 | silver 绊倒
Row 3: silver 自动化 | silver 均衡 | silver 勒紧 | silver 拳斗 | silver 万向斩
Row 4: silver 生产制造 | silver 延伸 | silver 非凡技艺 | silver 心神不宁 | silver 箭雨
Row 5: silver 探寻打击 | silver 震荡波 | silver 计策 | silver 无休手斧 | silver 究极防御

### cards11.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Portrait 3:4 atlas EXACTLY 5 columns x 5 rows of 25 DISTINCT vertical trading card illustrations. Perfect even grid edge to edge, ZERO borders, NO UI. Center each action. Strong bold closeup vignettes with dramatic motion and diverse angles, symbols, weapons, animals. 1 adult female sun knight short white bob amber eyes garnet scarf black plate gold sun pauldrons cracked gold greatsword, 2 adult dark-skinned female alchemist hunter long mint braids emerald feather mantle jade sickles, 3 male wandering duelist long tied black hair violet haori white camellias curved sword. Illustrate in this order, fill any spare cells with magical artifacts. NEVER print names.
Row 1: silver 究极打击 | silver 连射 | silver 战略大师 | silver 乱战 | silver 秘密技法
Row 2: silver 秘密武器 | silver 磁力 | silver 残虐天性 | silver 暴力 | silver 炼制药水
Row 3: silver 天选 | silver 流星锤 | silver 劫难 | silver 熵 | silver 永恒铠甲
Row 4: silver 金斧 | silver 未掘宝石 | silver 大奖 | silver 怀旧 | silver 撕碎
Row 5: silver 滚石 | silver 潦草急就 | cursed 巨石 | cursed 小刀 | cursed 金币

### cards12.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Portrait 3:4 atlas EXACTLY 5 columns x 5 rows of 25 DISTINCT vertical trading card illustrations. Perfect even grid edge to edge, ZERO borders, NO UI. Center each action. Strong bold closeup vignettes with dramatic motion and diverse angles, symbols, weapons, animals. 1 adult female sun knight short white bob amber eyes garnet scarf black plate gold sun pauldrons cracked gold greatsword, 2 adult dark-skinned female alchemist hunter long mint braids emerald feather mantle jade sickles, 3 male wandering duelist long tied black hair violet haori white camellias curved sword. Illustrate in this order, fill any spare cells with magical artifacts. NEVER print names.
Row 1: cursed 熔化金属 | cursed 灼伤 | cursed 诱惑 | cursed 铃铛的诅咒 | cursed 残留诅咒
Row 2: cursed 超级铁斩波 | cursed 超级银斩波 | cursed 超级金斩波 | cursed 超级痛击 | cursed 超级痛痛击
Row 3: cursed 超级痛痛痛击

### cast.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Landscape 2:1 seamless triptych of THREE equal-width full bleed vertical movie posters no gaps. Beautiful expressive waist up portraits filling each third, faces in upper third, bottom 24% falls to navy shadow for overlay. Red sun, turquoise forest and violet rain respectively. Left to right 1 adult female sun knight short white bob amber eyes garnet scarf black plate gold sun pauldrons cracked gold greatsword, 2 adult dark-skinned female alchemist hunter long mint braids emerald feather mantle jade sickles, 3 male wandering duelist long tied black hair violet haori white camellias curved sword.

### cooperative.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Square 3 columns and 2 rows atlas of six fantasy action card illustrations perfect equal seamless grid no borders. Top row warcry mob, sun fire, demon shield. Bottom row dagger orchestra, vanishing huntress, sneaking through shadows. 1 adult female sun knight short white bob amber eyes garnet scarf black plate gold sun pauldrons cracked gold greatsword, 2 adult dark-skinned female alchemist hunter long mint braids emerald feather mantle jade sickles, 3 male wandering duelist long tied black hair violet haori white camellias curved sword.

### embers.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. One transparent game sprite sheet 4 columns 2 rows, landscape 2:1. 8 equally spaced isolated animation frames of the SAME orange gold campfire burning on a pyramid of three logs with grey stones, tips dance left to right and back in a continuous loop. Fixed identical log size and position, padding on all sides. No ground.

### flask0.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Transparent sprite atlas EXACTLY 4 columns x 4 rows, square canvas. 16 isolated precious unique glass potion bottles, varied shapes, luminous rainbow liquids one centered in each equal square cell, transparent generous margins. Fill remaining cells with empty flasks. Names for meaning only, never print.
Row 1: 凝露饮 | 暖泉饮 | 朝阳饮 | 鲜血药水
Row 2: 灰水 | 士兵炖汤 | 毒药水 | 狡诈药水
Row 3: 罐装幽灵 | 一瓶酒 | 专注酊剂 | 火焰药水
Row 4: 爆炸药水 | 格挡药水 | 能量药水 | 迅捷药水

### flask1.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Transparent sprite atlas EXACTLY 4 columns x 4 rows, square canvas. 16 isolated precious unique glass potion bottles, varied shapes, luminous rainbow liquids one centered in each equal square cell, transparent generous margins. Fill remaining cells with empty flasks. Names for meaning only, never print.
Row 1: 虚弱药水 | 恐惧药水 | 锻造祝福 | 力量药水
Row 2: 敏捷药水 | 类固醇药水 | 速度药水 | 再生药水
Row 3: 复制药水 | 明晰提取物 | 异鱼之油 | 缚魂药水
Row 4: 癫狂之触 | 固化药水 | 痊愈药水 | 稳定血清

### flask2.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Transparent sprite atlas EXACTLY 4 columns x 4 rows, square canvas. 16 isolated precious unique glass potion bottles, varied shapes, luminous rainbow liquids one centered in each equal square cell, transparent generous margins. Fill remaining cells with empty flasks. Names for meaning only, never print.
Row 1: 铁心药水 | 蒸馏混沌 | 复生药水 | 果汁
Row 2: 混沌药水 | 仪式药水

### foe0.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Transparent sprite atlas EXACTLY 4 columns x 4 rows, square canvas. 16 isolated detailed entire monsters facing LEFT in fighting stance one centered in each equal square cell, transparent generous margins. Fill remaining cells with dragons. Names for meaning only, never print.
Row 1: 矿道猎犬 | 废弃凿岩机 | 锹甲虫 | 酸囊虫
Row 2: 洞穴蝙蝠 | 重锤监工 | 熔渣蜥蜴 | 风镐工
Row 3: 供气工 | 爆破工 | 炸药桶 | 盲眼矿兽
Row 4: 持镐食尸鬼 | 背筐食尸鬼 | 提灯食尸鬼 | 晶背兽

### foe1.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Transparent sprite atlas EXACTLY 4 columns x 4 rows, square canvas. 16 isolated detailed entire monsters facing LEFT in fighting stance one centered in each equal square cell, transparent generous margins. Fill remaining cells with dragons. Names for meaning only, never print.
Row 1: 铁甲河蟹 | 镜池水妖 | 石像鬼 | 守钟人
Row 2: 窃金鼠 | 护巢鼠 | 闸门守卫 | 巨型水蛭
Row 3: 镜廊剑士 | 镜中倒影 | 古城行刑官 | 钟楼守卫
Row 4: 银镜骑士 | 瘟疫医生 | 试药鼠 | 城墙弩炮

### foe2.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Transparent sprite atlas EXACTLY 4 columns x 4 rows, square canvas. 16 isolated detailed entire monsters facing LEFT in fighting stance one centered in each equal square cell, transparent generous margins. Fill remaining cells with dragons. Names for meaning only, never print.
Row 1: 断角斗士 | 网斗士 | 重装角斗士 | 金冠使者
Row 2: 仪仗卫兵 | 赤拳斗士 | 神殿裁判官 | 驯兽师
Row 3: 战狮 | 殿前死士 | 竞技场冠军 | 神殿战狮
Row 4: 戒律祭司 | 暴食·饕餮 | 色欲·美杜莎 | 怠惰·沉睡巨人

### foe3.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Transparent sprite atlas EXACTLY 4 columns x 4 rows, square canvas. 16 isolated detailed entire monsters facing LEFT in fighting stance one centered in each equal square cell, transparent generous margins. Fill remaining cells with dragons. Names for meaning only, never print.
Row 1: 嫉妒·镜中人 | 暴怒·米诺陶洛斯 | 傲慢·堕落天使 | 巨龙
Row 2: 赤铁矿 | 黑曜石 | 小天使甲 | 小天使乙

### frame.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. One rectangular tall collectible game card frame 3:4 portrait. Genuinely transparent hollow center. Thin ornate gilded rim, garnet cut gem corners and miniature gilt flying swallows. Frame flush against all four edges. NO plaque, no illustration, NO text, empty center 90 percent of surface.

### icons.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Square transparent game icon atlas precise 4 columns 4 rows equal square cells. Each centered isolated fully contained 80% size no frame. Row1 wolf head, horned demon head, campfire logs, treasure chest. Row2 skull king crown, merchant tent, mysterious glowing purple open book, dragon head. Row3 blue deck of cards, red scattered discard cards, pile of burning cards, sapphire lightning orb. Row4 ruby heart, gold coins, steel shield, golden winged compass. Vivid enamel with gold outlines.

### map.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. 16:9 dark landscape illuminated manuscript star atlas of floating islands over an abyss in gouache. Gilt antique celestial navigation instruments and fantastical whales at far edges, sparse faint cartography on dark Prussian blue aged parchment in broad center 75% for game map overlay, no pathways, no symbols, no words.

### overture.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Widescreen 16:9 title screen painting. Left 38 percent tranquil very dark blue clouds reserved empty for menu overlay. On RIGHT huge dynamic three-quarter closeup of adult female knight with windblown short white bob, amber eye, high garnet scarf sweeping off right, elaborate blackened plate with gilt sun feather motif, raising a luminous cracked sword diagonally, gazing over her shoulder at a delicate upside-down cathedral island suspended in a golden eclipse in the upper middle distance over an ocean of clouds. Vermilion swallows burst across ivory light. Daring low angle, intense face, exquisitely finished theatrical anime movie poster.

### plaque.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Single very wide horizontal game menu button, aspect 5 to 1. blank midnight blue enamel metal plaque, fine gold rim with tiny red swallow wings inlay at pointed ends. Central 80% completely plain navy. Tight crop. Transparent outside.

### relic0.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Transparent square game treasure icon atlas, exactly 5 rows by 5 columns, 25 unique glowing relic artifacts centered in equal square cells with generous padding, isolated with no frames or floor. Distinctive silhouettes rich jewel colors. Interpret these names visually from left to right top to bottom without writing. Fill remaining slots with amulets. 燃烧之血, 蛇之戒指, 心眼, 锚, 准备背包, 小血瓶, 铜质鳞片, 百年积木, 开心小花, 灯笼, 意外光滑的石头, 奥利哈钢, 药水腰带, 皇家枕头, 草莓, 打击木偶, 玩具扑翼飞机, 金刚杵, 战纹涂料, 砺刃石, 餐券, 昆虫标本, 发条靴, 弹珠袋, 古茶具套装

### relic1.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Transparent square game treasure icon atlas, exactly 5 rows by 5 columns, 25 unique glowing relic artifacts centered in equal square cells with generous padding, isolated with no frames or floor. Distinctive silhouettes rich jewel colors. Interpret these names visually from left to right top to bottom without writing. Fill remaining slots with amulets. 五轮书, 护喉甲, 摆动球, 节日拉炮, 红面具, 紫水晶茄子, 陶瓷小鱼, 赤牛, 孙子兵法, 捕梦网, 双节棍, 御守, 钢笔尖, 巨口储蓄罐, 地精之角, 船夹板, 墨水瓶, 手里剑, 开信刀, 带骨肉, 水银沙漏, 熔火之蛋, 干瘪之手, 精致折扇, 缩放仪

### relic2.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Transparent square game treasure icon atlas, exactly 5 rows by 5 columns, 25 unique glowing relic artifacts centered in equal square cells with generous padding, isolated with no frames or floor. Distinctive silhouettes rich jewel colors. Interpret these names visually from left to right top to bottom without writing. Fill remaining slots with amulets. 问号牌, 毒素之蛋, 白兽雕像, 永冻冰晶, 黑石护符, 永恒羽毛, 冻结之蛋, 苦无, 梨子, 日晷, 圆顶礼帽, 烛台, 金纸, 锁镰, 招财异鱼, 微型大炮, 招架盾, 活动星图, 爬行动物饰品, 波纹水盆, 闪亮口红, 碎石钻, 小邮箱, 音叉, 臂甲

### relic3.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Transparent square game treasure icon atlas, exactly 5 rows by 5 columns, 25 unique glowing relic artifacts centered in equal square cells with generous padding, isolated with no frames or floor. Distinctive silhouettes rich jewel colors. Interpret these names visually from left to right top to bottom without writing. Fill remaining slots with amulets. 不休陀螺, 冰淇淋, 螺类化石, 赌博筹码, 壶铃, 怀表, 历石, 钨合金棍, 蜥蜴尾巴, 斗篷扣, 鸟面瓮, 外卡钳, 舵盘, 枯木树枝, 毒巫娃娃, 生姜, 香炉, 芒果, 古钱币, 鸟居, 萝卜, 风箱, 吊灯, 棋子, 骇人头盔

### relic4.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Transparent square game treasure icon atlas, exactly 5 rows by 5 columns, 25 unique glowing relic artifacts centered in equal square cells with generous padding, isolated with no frames or floor. Distinctive silhouettes rich jewel colors. Interpret these names visually from left to right top to bottom without writing. Fill remaining slots with amulets. 彩虹戒指, 剃刀牙, 坚固钳子, 不安油灯, 烦人机关盒, 白星, 红头骨, 纸蛙, 自成型黏土, 卡戎之灰, 恶魔之舌, 损毁头盔, 异蛇头骨, 忍术卷轴, 铜钹, 纸鹤, 结实绷带, 螺线飞镖

### status0.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Square transparent game status effect icon atlas. EXACTLY 5 columns by 5 rows. One centered large bold painted emblem in each equal square, transparent padding, readable at 24px. Left to right top to bottom gauntlet, wing boot, cracked shield, broken sword, green skull, thorns, cracked armor, sun amulet, burning fist, blue eye, bloody claw, wind boot, steel plate, grey statue, steel fan, target, ghost, spectral card, twin cards, healing sprout, battlement, gold crown, angry mask, swirling stars, sleeping moon. Fill spare slots with stars.

### status1.png

Original anime fantasy game, lavish gouache brushwork with sharp cel ink edges and luminous broken gold leaf, deep Prussian blue shadows, atmospheric jewel colours, masterful silhouettes. No letters text watermark or logos. Square transparent game status effect icon atlas. EXACTLY 5 columns by 5 rows. One centered large bold painted emblem in each equal square, transparent padding, readable at 24px. Left to right top to bottom closed eye, metal scales, shattered glass, theatre masks, feather, crystal, chalice, imp, bell, phoenix, sword wing, demon sigil, sun sigil, crossed swords, blue tower shield, golden star arrow up, violet arrow down, lightning, crystal ball, fire heart. Fill spare slots with stars.

### strike0.png 至 strike3.png

各自使用同编号 foe 图集作为输入。

Edit reference sprite sheet. Preserve transparent background, exact 4 columns 4 rows equal cells, 16 original subjects exactly same order, design costume and palette. Change the POSE in each cell to the extreme of their attack toward the LEFT: jaws wide springing forward, claws extended and slashing; fighters thrust weapon or fist left; casters hurl a small magical flare to the left. Fierce momentum, flaring hair and capes. Keep each creature 80 percent of its cell with a clear transparent margin around EVERY subject, separated. No extra figures or lettering.
