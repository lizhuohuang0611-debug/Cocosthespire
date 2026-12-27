# 尖塔回响美术资源

本轮使用 GPT Image 生成原创地牢插画，成品在 `Resources/Art/`。角色名、数值和按钮文字由游戏使用[霞鹜文楷](https://github.com/lxgw/LxgwWenKai)排版，字体许可见同目录 OFL.txt。

首页以教堂石阶为视觉中心，左侧留暗部给菜单，薄雾单独缓慢漂移。战斗场景压低背景明度，让轮廓和武器先于环境细节进入视野。牌面以效果的动作或物件为主体，默认保留名称、插画和费用。悬停或瞄准时压暗插画并显示说明。

## 图集约定

- `Classes/UI/ArtCatalog.h` 按定义 ID 映射 317 张牌。槽位 0–299 使用 cards0 至 cards11，每张 5 列 5 行。300–310 使用 cards12，4 列 3 行，最后一格留空不用。325–330 使用 cooperative，3 列 2 行。
- 角色选择使用 cast 三联画。actors 每行一个角色，依次为待机、攻击和防御。姿势宽度各异，裁切与脚底位置见 `Classes/UI/BattleArt.h`。
- foe 与 strike 分别为怪物待机与攻击，均为 4 列 4 行且同一格对应同一敌人。icons 的第 12 格为费用和能量共用的暗色底盘。
- 更换透明图集后，使用 Agent Sprite Forge 的 sheet_qc.py spill 检查等分网格。对越界的图形按实际透明边界校准 `Classes/UI/ArtRegions.h`，再检查游戏使用的矩形。坐标从左上角起算，单位为像素。等分网格报告无法验证自定义裁切。
- 首页雾层、按钮底板、卡框均使用独立透明图。按钮命中范围由界面布局决定。

## 生成提示词

### actors.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Square transparent PNG, exactly 3x3 grid, nine separate isolated FULL BODY game sprites facing RIGHT. All rows left column idle middle attack right block. Equal square cells, 12% clear padding in every cell, feet near bottom. Identity by row: Heavy knight in ribbed black steel, closed flat greathelm with a single vertical scar, torn crimson mantle, broad cleaver sword and kite shield. Plague alchemist with bone raven beak mask, sage hood and many leather pouches and green poison flask. Wiry grey hooded assassin with half mask, ragged indigo scarf, twin hooked knives. Row1 standing sword down / wide overhead chopping swing / kneeling behind shield. Row2 stooped stirring / leaning back throwing a little green bottle / hunched hiding under cape. Row3 low crouch / flying split leap double slash / wide stance crossed knives parry. Anatomical action poses, ivory edge light, no background, no ground or shadows.

### arena.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. 16:9 wide side-view painted environment, empty underground medieval prison crypt. Dark quiet massive masonry and ribbed arches receding to one barred stair in center with muted cool light filtering through, hanging chains and a pair of tiny glowing wall sconces. Huge unbroken horizontal playable stone floor starts 54 percent from top. Edge to edge stage with open flat floor, both sides quiet mid charcoal behind combatants. No people or monsters, no foreground objects, no sky.

### cards0.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Portrait 3:4 contact sheet. Strict regular matrix of FIVE columns and FIVE rows, exactly 25 individual tall borderless full bleed TRADING CARD paintings, aligned equal widths and heights from edge to edge, no margins, gutters, frames or labels. Each cell is a self contained dark environment with ONE LARGE clear iconic object in action, brush-cut highlights against deep shadows; dynamic angled compositions, subject in central 70 percent with corners quiet. Distinctive physical metaphors for effects, no faces, no portraits, no humans. Never render text. Render subjects in strict order left to right row by row.
Row 1: single broad steel sword cutting diagonally | battered red kite shield front on | mace smashing cracked breastplate | burning axe splitting into twin copies | spiked shield ramming stone
Row 2: shattered barricade with red smear | charcoal sword consuming playing card | ram horn war helmet butting deck | curving silver slash across shield | molten gauntlet denting iron
Row 3: radiating swords meeting one point | bronze sword pommel scattering cards | sword wound with red tendon | three flying crescent blades | lightning splitting gravestones
Row 4: two parallel blades slashing | red hot armor on anvil | red blood brick rampart | burning top card of deck | arrows bouncing off pauldron
Row 5: duel glove on split shield | trembling cracked chalice | steel tower shield crushing paper | ash caked blade rising from embers | colossal iron warhammer

### cards1.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Portrait 3:4 contact sheet. Strict regular matrix of FIVE columns and FIVE rows, exactly 25 individual tall borderless full bleed TRADING CARD paintings, aligned equal widths and heights from edge to edge, no margins, gutters, frames or labels. Each cell is a self contained dark environment with ONE LARGE clear iconic object in action, brush-cut highlights against deep shadows; dynamic angled compositions, subject in central 70 percent with corners quiet. Distinctive physical metaphors for effects, no faces, no portraits, no humans. Never render text. Render subjects in strict order left to right row by row.
Row 1: spikes through split plate | axe prying armor apart | two dueling broadswords | blood drop piercing spike | howling war horn in smoke
Row 2: coins and stolen cards | rolling spiked wheel | barbed red twin hooks | stomping iron boot | charging battering ram
Row 3: fist striking up into armor | whirlwind of swords | three pages under wax seal | blood draining into two coals | contract burning into paired leaves
Row 4: massive carved stone fist | twin sticks beating war drum | eye etched in steel shield | coiled steel spring behind shield | wall of fire around buckler
Row 5: three lit ritual candles | sword pulled from coals | flaming axe behind shield | ash turning into steel scales | saw blade cutting split mail

### cards10.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Portrait 3:4 contact sheet. Strict regular matrix of FIVE columns and FIVE rows, exactly 25 individual tall borderless full bleed TRADING CARD paintings, aligned equal widths and heights from edge to edge, no margins, gutters, frames or labels. Each cell is a self contained dark environment with ONE LARGE clear iconic object in action, brush-cut highlights against deep shadows; dynamic angled compositions, subject in central 70 percent with corners quiet. Distinctive physical metaphors for effects, no faces, no portraits, no humans. Never render text. Render subjects in strict order left to right row by row.
Row 1: iron bomb with burning fuse | spyglass over two cards | blindfold in dust | whirl of cards in wind | candle flame over open book
Row 2: buried card under stacked deck | owl feather on buckler | broken cracked mirror with spiral | fast slim blade cutting wind | tripwire catching boot
Row 3: gear machine dispensing cards | balanced scales with shield | straps tightening on defensive plates | boxing fist splintering shield | starburst of swords
Row 4: forge making two embers | shield echoed in time | twin feather and gauntlet | two nervous shaking pages | rain of arrows around sealed cards
Row 5: sword uncovering three cards | concentric shockwaves cracking ground | chess rook shuffling cards | returning hand axe | massive reinforced shield

### cards11.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Portrait 3:4 contact sheet. Strict regular matrix of FIVE columns and FIVE rows, exactly 25 individual tall borderless full bleed TRADING CARD paintings, aligned equal widths and heights from edge to edge, no margins, gutters, frames or labels. Each cell is a self contained dark environment with ONE LARGE clear iconic object in action, brush-cut highlights against deep shadows; dynamic angled compositions, subject in central 70 percent with corners quiet. Distinctive physical metaphors for effects, no faces, no portraits, no humans. Never render text. Render subjects in strict order left to right row by row.
Row 1: huge two handed executioner sword | repeating crossbow volley | three chess pieces on cards | tangled melee weapons | hidden scroll in book
Row 2: hidden knife inside hollow book | horseshoe magnet attracting cards | barbed thorns twisting chain | three weapons from cards | alchemical still and flask
Row 3: rare cards under a shaft of light | spiked meteor flail on chain | broken blade spawning cards | disintegrating changing cube | ancient plated breastplate
Row 4: axe of dull solid gold | raw uncut ruby in rock | open prize chest with three cards | timeworn framed card | ripping iron talons
Row 5: growing rolling boulder | quill spilling ink on cards | huge jagged boulder | small plain shiv | single minted gold coin

### cards12.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Landscape 1:1 contact sheet. Strict regular matrix of FOUR columns and THREE rows, exactly 12 individual tall borderless full bleed TRADING CARD paintings, aligned equal widths and heights from edge to edge, no margins, gutters, frames or labels. Each cell is a self contained dark environment with ONE LARGE clear iconic object in action, brush-cut highlights against deep shadows; dynamic angled compositions, subject in central 70 percent with corners quiet. Distinctive physical metaphors for effects, no faces, no portraits, no humans. Never render text. Render subjects in strict order left to right row by row.
Row 1: crucible spilling molten metal | charred glove on embers | three cards turning to stone | cursed church bell chained
Row 2: black thorn clinging to parchment | iron sword wave across iron shield | silver wave and silver shield | golden wave and golden shield
Row 3: mace making two cracks | double hammer shattering plate | three heavy spiked maces breaking armor | empty dungeon arch

### cards2.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Portrait 3:4 contact sheet. Strict regular matrix of FIVE columns and FIVE rows, exactly 25 individual tall borderless full bleed TRADING CARD paintings, aligned equal widths and heights from edge to edge, no margins, gutters, frames or labels. Each cell is a self contained dark environment with ONE LARGE clear iconic object in action, brush-cut highlights against deep shadows; dynamic angled compositions, subject in central 70 percent with corners quiet. Distinctive physical metaphors for effects, no faces, no portraits, no humans. Never render text. Render subjects in strict order left to right row by row.
Row 1: burnt paper forming plate armor | bloody brazier | flaming iron bicep bracer | three spinning axes in air | ripped red iron chain
Row 2: startled galloping hoof | slate armor scales | wolf jaws tearing a page | four jets of flame | fanged goblet at feast
Row 3: demonic fire consuming cards | shackled broken hammer | three charred torn scrolls | raking bloody claws | twin knuckle dusters pounding scroll
Row 4: glowing branding iron | cascade of flying cards | crushing iron crown | monolithic sealed tower gate | hourglass filled with red potion
Row 5: sacrificial dagger above goblet | row of striking iron fists | cards becoming huge rocks | bundle of firewood and pages | war axe pulled from scrap heap

### cards3.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Portrait 3:4 contact sheet. Strict regular matrix of FIVE columns and FIVE rows, exactly 25 individual tall borderless full bleed TRADING CARD paintings, aligned equal widths and heights from edge to edge, no margins, gutters, frames or labels. Each cell is a self contained dark environment with ONE LARGE clear iconic object in action, brush-cut highlights against deep shadows; dynamic angled compositions, subject in central 70 percent with corners quiet. Distinctive physical metaphors for effects, no faces, no portraits, no humans. Never render text. Render subjects in strict order left to right row by row.
Row 1: stone fortress wall | tattered crimson cloak | charcoal claws grasping white page | demon horns growing from armor | flaming steel broadsword
Row 2: spiked shield throwing darts | eternal ember in lamp | double layered kite shields | black midnight bell above ashes | arrows embedded in hide shield
Row 3: hammer shattering shield in five | rotting green pages | single straight dagger striking | battered round wooden buckler | knife slicing bowstring
Row 4: torn hood draped over buckler | rain of steel daggers | flying knife through playing card | pole vault staff sweep | two shivs emerging from sheath
Row 5: poison dripping stiletto | hunting trap with two feathers | four ricocheting steel balls | razor slicing rope | leather fist bursting through cloth

### cards4.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Portrait 3:4 contact sheet. Strict regular matrix of FIVE columns and FIVE rows, exactly 25 individual tall borderless full bleed TRADING CARD paintings, aligned equal widths and heights from edge to edge, no margins, gutters, frames or labels. Each cell is a self contained dark environment with ONE LARGE clear iconic object in action, brush-cut highlights against deep shadows; dynamic angled compositions, subject in central 70 percent with corners quiet. Distinctive physical metaphors for effects, no faces, no portraits, no humans. Never render text. Render subjects in strict order left to right row by row.
Row 1: compass predicting arrow arc | boots somersault above two cards | three shivs swirling | dagger behind dark cloak | green poison bottle with skull stopper
Row 2: arrow deflected by blade | two rolling bucklers | cracked screeching whistle | card hidden in bracer | coiled viper striking
Row 3: arrow through ghost cloth | knife in back of breastplate | rushing armored boot | echoing silver slash waves | row of daggers in bullseye
Row 4: fan of throwing darts | skull over discarded cards | crossbow sight with bullseye | pouncing black cat claws | scalpel cutting hair
Row 5: row of piercing spears | noose tightening on wood | three playing cards tumbling | translucent trailing shields | bouncing green flask splashing thrice

### cards5.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Portrait 3:4 contact sheet. Strict regular matrix of FIVE columns and FIVE rows, exactly 25 individual tall borderless full bleed TRADING CARD paintings, aligned equal widths and heights from edge to edge, no margins, gutters, frames or labels. Each cell is a self contained dark environment with ONE LARGE clear iconic object in action, brush-cut highlights against deep shadows; dynamic angled compositions, subject in central 70 percent with corners quiet. Distinctive physical metaphors for effects, no faces, no portraits, no humans. Never render text. Render subjects in strict order left to right row by row.
Row 1: bubbling green cauldron | dice rolling across cards | escape rope through iron bars | pair of cards under lock | stripped broken shield
Row 2: buckler hiding playing card | green poisonous fog over graves | two hidden knives cutting cards | low sweeping boot | green vapor forming shield
Row 3: spring trap flicking two cards | single sideways ghost footprint | black chess knight over coal | three knives from sleeve | two vials reacting together
Row 4: shiv hitting center target | winged leather boots | endless row of knife hilts | dripping green vapor cloud | ghostly transparent knife
Row 5: running boot kicking darts | knife through mail seam | empty card case bursting with blades | bloodstained deck pinned by blade | hunting bow over gold coins

### cards6.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Portrait 3:4 contact sheet. Strict regular matrix of FIVE columns and FIVE rows, exactly 25 individual tall borderless full bleed TRADING CARD paintings, aligned equal widths and heights from edge to edge, no margins, gutters, frames or labels. Each cell is a self contained dark environment with ONE LARGE clear iconic object in action, brush-cut highlights against deep shadows; dynamic angled compositions, subject in central 70 percent with corners quiet. Distinctive physical metaphors for effects, no faces, no portraits, no humans. Never render text. Render subjects in strict order left to right row by row.
Row 1: red syringe with two leaves | two black ink knives suspended in splash | bolts frozen around hourglass | two exploding scrolls | acid wave eating cards
Row 2: bed of shivs springing upward | rusting wilted sword | three ghost cards under crescent moon | exploding poison balloon | doubled shadow shield
Row 3: black footprints behind discarded cards | tornado of steel shards | thorn covered bracer | stack of ghost shields | venom poured down blade
Row 4: fan made of knives | pinned battle schematics | nest of striking snakes | open tool roll | claw tracks leading to snare
Row 5: tied bundle of cards | mixing two poisons into ally blade | two spears pinning target | weight crushing blade | wraith cloak with two wisps

### cards7.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Portrait 3:4 contact sheet. Strict regular matrix of FIVE columns and FIVE rows, exactly 25 individual tall borderless full bleed TRADING CARD paintings, aligned equal widths and heights from edge to edge, no margins, gutters, frames or labels. Each cell is a self contained dark environment with ONE LARGE clear iconic object in action, brush-cut highlights against deep shadows; dynamic angled compositions, subject in central 70 percent with corners quiet. Distinctive physical metaphors for effects, no faces, no portraits, no humans. Never render text. Render subjects in strict order left to right row by row.
Row 1: single hooked saber mid slash | dark narrow steel shield | paired incense sticks | buckler returning a card | slash across folded crimson robes
Row 2: straw hat spinning like saw | twin swords crossed | spear through red silk | two swallows in cutting arc | ambush blade scattering pages
Row 3: saber and spilled wine cup | sword with centered white glint | chain of cutting crescents | gauntlet cut at wrist | blades parrying at one spark
Row 4: pair of feathers on breath | cut falling playing card | mockery jester bell | stepping stones over cards | thick dull metal plate
Row 5: straw hat deflecting arrows | spiral of mist around coal | sword sliding into scabbard | twin winged shields | snapped armor straps under sword

### cards8.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Portrait 3:4 contact sheet. Strict regular matrix of FIVE columns and FIVE rows, exactly 25 individual tall borderless full bleed TRADING CARD paintings, aligned equal widths and heights from edge to edge, no margins, gutters, frames or labels. Each cell is a self contained dark environment with ONE LARGE clear iconic object in action, brush-cut highlights against deep shadows; dynamic angled compositions, subject in central 70 percent with corners quiet. Distinctive physical metaphors for effects, no faces, no portraits, no humans. Never render text. Render subjects in strict order left to right row by row.
Row 1: two needles piercing heart | triple parallel saber strokes | knife shadow on wall | sword scabbard splitting page in two | shattered helmet with five sparks
Row 2: two stones falling into well | salt falling on slashed leather | two pages turning above wine jar | sudden paired blade draw from sheath | heart of solid carved stone
Row 3: three incense coils rising | opposing swords locked together | red herring fish with twin shadows | green serpent in healing chalice | heart freed from two chains
Row 4: three edged shield | wooden practice blade | lightning inside glass jar of pages | two turning cards with hourglass | wine cup overflowing three cards
Row 5: brass pendulum and ember | pair of fading blank pages | ten beads on rosary | mirror reflecting a card | shield formed of incense

### cards9.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Portrait 3:4 contact sheet. Strict regular matrix of FIVE columns and FIVE rows, exactly 25 individual tall borderless full bleed TRADING CARD paintings, aligned equal widths and heights from edge to edge, no margins, gutters, frames or labels. Each cell is a self contained dark environment with ONE LARGE clear iconic object in action, brush-cut highlights against deep shadows; dynamic angled compositions, subject in central 70 percent with corners quiet. Distinctive physical metaphors for effects, no faces, no portraits, no humans. Never render text. Render subjects in strict order left to right row by row.
Row 1: mirrored knives | splitting bamboo | one dazzling slash over darkness | storm of slashing blades | incense turns into iron fist
Row 2: dawn behind shield | two pages catching sparks | corked wine flask | stream flowing through torn armor | crown above eyes on dice
Row 3: ghost armor and hourglass | ascending staircase of swords | wine barrel and three pages | illusory blade before shield | black iron manacles
Row 4: three cards under lantern | stage curtain bursting with daggers | scroll folded into shield | unsheathed silver sword and page | two pages ripped loose
Row 5: pouch releasing a card | skull cracking above towering deck | red emergency lever behind iron wall | three leaves disintegrating in smoke | five spinning steel cards

### cast.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Landscape 2:1 full bleed triptych. Exactly THREE equal width vertical painted panels touching at 1/3 and 2/3. Waist-up character select illustrations, three distinct adult adventurers, each fills its own panel, helmet centered in upper third. Left to right: Heavy knight in ribbed black steel, closed flat greathelm with a single vertical scar, torn crimson mantle, broad cleaver sword and kite shield. Plague alchemist with bone raven beak mask, sage hood and many leather pouches and green poison flask. Wiry grey hooded assassin with half mask, ragged indigo scarf, twin hooked knives. Left is monumental frontal sword planted down, middle hunched profile inspecting vial balanced in raised hand, right twisting back over shoulder drawing blades. Each panel dark hazy stone behind, silhouette edges in bone highlights, lower 25% fades to near black for title. No borders.

### cooperative.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Landscape 9:8 contact sheet. Strict regular matrix of THREE columns and TWO rows, exactly 6 individual tall borderless full bleed TRADING CARD paintings, aligned equal widths and heights from edge to edge, no margins, gutters, frames or labels. Each cell is a self contained dark environment with ONE LARGE clear iconic object in action, brush-cut highlights against deep shadows; dynamic angled compositions, subject in central 70 percent with corners quiet. Distinctive physical metaphors for effects, no faces, no portraits, no humans. Never render text. Render subjects in strict order left to right row by row.
Row 1: linked fists raising twin red banners | flaming gauntlet passing strength to ally | twin horned shields with blood drop
Row 2: two pairs of musical flying daggers | fading paired winged boots | hidden buckler behind twin daggers

### embers.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. One transparent game sprite sheet 4 columns 2 rows, landscape 2:1. 8 equally spaced isolated animation frames of the SAME orange gold campfire burning on a pyramid of three logs with grey stones, tips dance left to right and back in a continuous loop. Fixed identical log size and position, padding on all sides. No ground. Very important: 12 percent clear transparent space on all sides of each cell. No cast shadows or ground.

### flask0.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Transparent sprite atlas EXACTLY 4 columns x 4 rows, square canvas. 16 isolated apothecary corked antique glass potion bottles, varied shapes, muted colored liquids one centered in each equal square cell, transparent generous margins. Fill remaining cells with empty flasks. Names for meaning only, never print.
Row 1: 凝露饮 | 暖泉饮 | 朝阳饮 | 鲜血药水
Row 2: 灰水 | 士兵炖汤 | 毒药水 | 狡诈药水
Row 3: 罐装幽灵 | 一瓶酒 | 专注酊剂 | 火焰药水
Row 4: 爆炸药水 | 格挡药水 | 能量药水 | 迅捷药水 Very important: 12 percent clear transparent space on all sides of each cell. No cast shadows or ground.

### flask1.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Transparent sprite atlas EXACTLY 4 columns x 4 rows, square canvas. 16 isolated apothecary corked antique glass potion bottles, varied shapes, muted colored liquids one centered in each equal square cell, transparent generous margins. Fill remaining cells with empty flasks. Names for meaning only, never print.
Row 1: 虚弱药水 | 恐惧药水 | 锻造祝福 | 力量药水
Row 2: 敏捷药水 | 类固醇药水 | 速度药水 | 再生药水
Row 3: 复制药水 | 明晰提取物 | 异鱼之油 | 缚魂药水
Row 4: 癫狂之触 | 固化药水 | 痊愈药水 | 稳定血清 Very important: 12 percent clear transparent space on all sides of each cell. No cast shadows or ground.

### flask2.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Transparent sprite atlas EXACTLY 4 columns x 4 rows, square canvas. 16 isolated apothecary corked antique glass potion bottles, varied shapes, muted colored liquids one centered in each equal square cell, transparent generous margins. Fill remaining cells with empty flasks. Names for meaning only, never print.
Row 1: 铁心药水 | 蒸馏混沌 | 复生药水 | 果汁
Row 2: 混沌药水 | 仪式药水 Very important: 12 percent clear transparent space on all sides of each cell. No cast shadows or ground.

### foe0.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Transparent sprite atlas EXACTLY 4 columns x 4 rows, square canvas. 16 isolated detailed entire monsters facing LEFT in varied menacing idle poses, grotesque cursed creatures, workers as undead, all readable with pale ivory rim light one centered in each equal square cell, transparent generous margins. Fill remaining cells with dragons. Names for meaning only, never print.
Row 1: 矿道猎犬 | 废弃凿岩机 | 锹甲虫 | 酸囊虫
Row 2: 洞穴蝙蝠 | 重锤监工 | 熔渣蜥蜴 | 风镐工
Row 3: 供气工 | 爆破工 | 炸药桶 | 盲眼矿兽
Row 4: 持镐食尸鬼 | 背筐食尸鬼 | 提灯食尸鬼 | 晶背兽 Very important: 12 percent clear transparent space on all sides of each cell. No cast shadows or ground.

### foe1.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Transparent sprite atlas EXACTLY 4 columns x 4 rows, square canvas. 16 isolated detailed entire monsters facing LEFT in varied menacing idle poses, grotesque cursed creatures, workers as undead, all readable with pale ivory rim light one centered in each equal square cell, transparent generous margins. Fill remaining cells with dragons. Names for meaning only, never print.
Row 1: 铁甲河蟹 | 镜池水妖 | 石像鬼 | 守钟人
Row 2: 窃金鼠 | 护巢鼠 | 闸门守卫 | 巨型水蛭
Row 3: 镜廊剑士 | 镜中倒影 | 古城行刑官 | 钟楼守卫
Row 4: 银镜骑士 | 瘟疫医生 | 试药鼠 | 城墙弩炮 Very important: 12 percent clear transparent space on all sides of each cell. No cast shadows or ground.

Remove the grey background and all shadows completely to real alpha transparency. Isolate all sixteen monsters individually preserving the exact regular 4x4 grid, same appearance and order of sprites, shrink each slightly so there is an empty margin on all sides around every sprite.

### foe2.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Transparent sprite atlas EXACTLY 4 columns x 4 rows, square canvas. 16 isolated detailed entire monsters facing LEFT in varied menacing idle poses, grotesque cursed creatures, workers as undead, all readable with pale ivory rim light one centered in each equal square cell, transparent generous margins. Fill remaining cells with dragons. Names for meaning only, never print.
Row 1: 断角斗士 | 网斗士 | 重装角斗士 | 金冠使者
Row 2: 仪仗卫兵 | 赤拳斗士 | 神殿裁判官 | 驯兽师
Row 3: 战狮 | 殿前死士 | 竞技场冠军 | 神殿战狮
Row 4: 戒律祭司 | 暴食·饕餮 | 色欲·美杜莎 | 怠惰·沉睡巨人 Very important: 12 percent clear transparent space on all sides of each cell. No cast shadows or ground.

### foe3.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Transparent sprite atlas EXACTLY 4 columns x 4 rows, square canvas. 16 isolated detailed entire monsters facing LEFT in varied menacing idle poses, grotesque cursed creatures, workers as undead, all readable with pale ivory rim light one centered in each equal square cell, transparent generous margins. Fill remaining cells with dragons. Names for meaning only, never print.
Row 1: 嫉妒·镜中人 | 暴怒·米诺陶洛斯 | 傲慢·堕落天使 | 巨龙
Row 2: 赤铁矿 | 黑曜石 | 小天使甲 | 小天使乙
Row 3: dark dragon | wraith | chain | hound
Row 4: wolf | drake | golem | bat Very important: 12 percent clear transparent space on all sides of each cell. No cast shadows or ground.

### frame.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Single ultra simple rectangular thin worn blackened iron card border trim with four small dull brass corner braces, very fine 2 percent edge thickness. Flat straight front view. Portrait 3:4 full canvas. Entire center completely transparent cutout. no decorations, no text panels, no background, no external padding.

### icons.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Square transparent PNG 4 columns x 4 rows. Exactly 16 isolated painted RPG inventory icons, one centered per identical square with wide 14% transparent padding on each side, solid bold shapes with high value contrast. Left to right rows: 1 snarling direwolf head, horned beast skull, orange campfire, iron bound wooden chest. 2 crowned skull, merchant stall ragged awning, open ancient tome, red dragon head. 3 stacked black playing cards, scattered maroon cards, burnt cards in embers, very plain blank round matte almost black leather disk with very thin bronze rim and empty DARK center for a number. 4 red anatomical heart, stack old gold coins, steel shield, old compass. No ground or shadows.

### map.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. 16:9 widescreen environment from high above: vertiginous spiral stone staircase circling the shaft of a vast abandoned underground gothic prison. Dungeon architecture, sealed doors and torch niches confined to outer edges. Central 70% quiet dark charcoal mist, low contrast behind a game route overlay. No actual map symbols or lines. No people.

### mist.png

Transparent atmospheric game overlay, very wide 4:1. A single very thin bank of naturally curling translucent ash grey ground mist, subtle soft fine wisps, sparse, fades completely to transparency on all four sides, western gothic ink and oils. Isolated on real alpha transparency. No environment, ground, figures, symbols or text.

### overture.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. 16:9 widescreen main menu key art, dark and beautiful. An immense weathered cathedral carved into a cliff, gate like a beast's open jaws flanked by stone horned sentinels, a stair vanishing into a candlelit tomb beneath, high crooked spires fading in mist. Asymmetric composition, focus at right two thirds against a pale slit of grey stormlight, huge near-black silhouette of a buttress framing entire LEFT 38% as empty calm shadow for menu. A single faded bloodred hanging banner. No people.

### plaque.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Single flat front view horizontal 3:1 rectangular game button asset, blank dark brown near black leather inlay, very thin brushed dull iron edge with tiny bronze rivets at far ends only, subtly chipped corners. No motifs. Center 90 percent perfectly empty uniformly almost black. Fills image to edges with no padding. Transparent outside.

### relic0.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Transparent square game treasure icon atlas, exactly 5 rows by 5 columns, 25 unique aged dungeon relics centered in equal square cells with generous padding, isolated with no frames or floor. Distinctive silhouettes subdued pigment. Interpret these names visually from left to right top to bottom without writing. Fill remaining slots with amulets. 燃烧之血, 蛇之戒指, 心眼, 锚, 准备背包, 小血瓶, 铜质鳞片, 百年积木, 开心小花, 灯笼, 意外光滑的石头, 奥利哈钢, 药水腰带, 皇家枕头, 草莓, 打击木偶, 玩具扑翼飞机, 金刚杵, 战纹涂料, 砺刃石, 餐券, 昆虫标本, 发条靴, 弹珠袋, 古茶具套装 Very important: 12 percent clear transparent space on all sides of each cell. No cast shadows or ground.

### relic1.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Transparent square game treasure icon atlas, exactly 5 rows by 5 columns, 25 unique aged dungeon relics centered in equal square cells with generous padding, isolated with no frames or floor. Distinctive silhouettes subdued pigment. Interpret these names visually from left to right top to bottom without writing. Fill remaining slots with amulets. 五轮书, 护喉甲, 摆动球, 节日拉炮, 红面具, 紫水晶茄子, 陶瓷小鱼, 赤牛, 孙子兵法, 捕梦网, 双节棍, 御守, 钢笔尖, 巨口储蓄罐, 地精之角, 船夹板, 墨水瓶, 手里剑, 开信刀, 带骨肉, 水银沙漏, 熔火之蛋, 干瘪之手, 精致折扇, 缩放仪 Very important: 12 percent clear transparent space on all sides of each cell. No cast shadows or ground.

### relic2.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Transparent square game treasure icon atlas, exactly 5 rows by 5 columns, 25 unique aged dungeon relics centered in equal square cells with generous padding, isolated with no frames or floor. Distinctive silhouettes subdued pigment. Interpret these names visually from left to right top to bottom without writing. Fill remaining slots with amulets. 问号牌, 毒素之蛋, 白兽雕像, 永冻冰晶, 黑石护符, 永恒羽毛, 冻结之蛋, 苦无, 梨子, 日晷, 圆顶礼帽, 烛台, 金纸, 锁镰, 招财异鱼, 微型大炮, 招架盾, 活动星图, 爬行动物饰品, 波纹水盆, 闪亮口红, 碎石钻, 小邮箱, 音叉, 臂甲 Very important: 12 percent clear transparent space on all sides of each cell. No cast shadows or ground.

### relic3.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Transparent square game treasure icon atlas, exactly 5 rows by 5 columns, 25 unique aged dungeon relics centered in equal square cells with generous padding, isolated with no frames or floor. Distinctive silhouettes subdued pigment. Interpret these names visually from left to right top to bottom without writing. Fill remaining slots with amulets. 不休陀螺, 冰淇淋, 螺类化石, 赌博筹码, 壶铃, 怀表, 历石, 钨合金棍, 蜥蜴尾巴, 斗篷扣, 鸟面瓮, 外卡钳, 舵盘, 枯木树枝, 毒巫娃娃, 生姜, 香炉, 芒果, 古钱币, 鸟居, 萝卜, 风箱, 吊灯, 棋子, 骇人头盔 Very important: 12 percent clear transparent space on all sides of each cell. No cast shadows or ground.

### relic4.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Transparent square game treasure icon atlas, exactly 5 rows by 5 columns, 25 unique aged dungeon relics centered in equal square cells with generous padding, isolated with no frames or floor. Distinctive silhouettes subdued pigment. Interpret these names visually from left to right top to bottom without writing. Fill remaining slots with amulets. 彩虹戒指, 剃刀牙, 坚固钳子, 不安油灯, 烦人机关盒, 白星, 红头骨, 纸蛙, 自成型黏土, 卡戎之灰, 恶魔之舌, 损毁头盔, 异蛇头骨, 忍术卷轴, 铜钹, 纸鹤, 结实绷带, 螺线飞镖 Very important: 12 percent clear transparent space on all sides of each cell. No cast shadows or ground.

### status0.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Square transparent game status effect icon atlas. EXACTLY 5 columns by 5 rows. One centered large bold painted emblem in each equal square, transparent padding, readable at 24px. Left to right top to bottom gauntlet, wing boot, cracked shield, broken sword, green skull, thorns, cracked armor, sun amulet, burning fist, blue eye, bloody claw, wind boot, steel plate, grey statue, steel fan, target, ghost, spectral card, twin cards, healing sprout, battlement, gold crown, angry mask, swirling stars, sleeping moon. Fill spare slots with stars. Very important: 12 percent clear transparent space on all sides of each cell. No cast shadows or ground.

### status1.png

Original western gothic dungeon game. Expressive dark tempera and dry brush over carved black ink, broad broken shadows, tactile worn materials, sharp graphic silhouettes. Restrained palette of soot, tarnished iron, parchment ivory, oxblood, cold mist and pinpoint amber. No lettering, UI, logo, symbols of writing, sparkle, glossy gold or anime. Square transparent game status effect icon atlas. EXACTLY 5 columns by 5 rows. One centered large bold painted emblem in each equal square, transparent padding, readable at 24px. Left to right top to bottom closed eye, metal scales, shattered glass, theatre masks, feather, crystal, chalice, imp, bell, phoenix, sword wing, demon sigil, sun sigil, crossed swords, blue tower shield, golden star arrow up, violet arrow down, lightning, crystal ball, fire heart. Fill spare slots with stars. Very important: 12 percent clear transparent space on all sides of each cell. No cast shadows or ground.

### strike0.png

Edit this transparent square monster sprite atlas. Preserve exact same four columns four rows, order, identity, materials, scale and palette of each monster at same grid point. Redraw every one in unmistakable fierce lunging attack to LEFT with dynamic distinct body pose, jaws agape, blades swinging, no motion effects, no extra items or floor, transparent margin 10 percent around each, no cropping, no text.

Edit only padding inside this transparent square 4 by 4 atlas. Very important: SHRINK all 16 individual monster sprites to 72% of their current size, centered in their own respective grid cells. Provide wide even TRANSPARENT gutters between sprites so NO weapon or wing reaches next cell, 16 FULL figures with separation including leftmost and rightmost. Retain precisely the same 16 different monsters in same attack pose, same order, original colors and detailed ink style. True alpha channel, no background, no text, no lines, no shadows.

### strike1.png

Edit this transparent square monster sprite atlas. Preserve exact same four columns four rows, order, identity, materials, scale and palette of each monster at same grid point. Redraw every one in unmistakable fierce lunging attack to LEFT with dynamic distinct body pose, jaws agape, blades swinging, no motion effects, no extra items or floor, transparent margin 10 percent around each, no cropping, no text.

### strike2.png

Edit this transparent square monster sprite atlas. Preserve exact same four columns four rows, order, identity, materials, scale and palette of each monster at same grid point. Redraw every one in unmistakable fierce lunging attack to LEFT with dynamic distinct body pose, jaws agape, blades swinging, no motion effects, no extra items or floor, transparent margin 10 percent around each, no cropping, no text.

Edit only padding inside this transparent square 4 by 4 atlas. Very important: SHRINK all 16 individual monster sprites to 72% of their current size, centered in their own respective grid cells. Provide wide even TRANSPARENT gutters between sprites so NO weapon or wing reaches next cell, 16 FULL figures with separation including leftmost and rightmost. Retain precisely the same 16 different monsters in same attack pose, same order, original colors and detailed ink style. True alpha channel, no background, no text, no lines, no shadows.

### strike3.png

Edit this transparent square monster sprite atlas. Preserve exact same four columns four rows, order, identity, materials, scale and palette of each monster at same grid point. Redraw every one in unmistakable fierce lunging attack to LEFT with dynamic distinct body pose, jaws agape, blades swinging, no motion effects, no extra items or floor, transparent margin 10 percent around each, no cropping, no text.
