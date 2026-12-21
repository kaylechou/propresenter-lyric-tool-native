# .pro 导出待补四项字段核对（2026-12-16）

只读核对，未改代码。对象：`core/src/pro_export.cpp` 现有导出 vs 四项待补
（歌名页转场 / 媒体引用 action / 装饰元素 / 英文译文行与逐字拼音布局）。

## 来源与方法

- schema：`../hidden_files/pro21/protos/`（ProPresenter 21.4.2 恢复 schema）。
- 样件实测：`../files/ProPresenter真实样件分析-2026-12-15.md` +
  `../hidden_files/pro-samples-20261215/{dump,audit,summary,checks}.txt`，
  并用 `../hidden_files/pro21/protos_py/presentation_pb2` 对 6 个原始样件
  （`~/workspace/user/files/*.pro`，不含 Make_Me_More_Like_You 系列）只读重解析，
  逐项取转场/媒体/装饰的精确值与字段存在性（下文「实测」即此）。
- 对照版脚本：`../hidden_files/duizhao-20261215/build.py`（五首歌）、
  `build_dujing.py`（读经，附带核对）、`verify.py`。
- 现状代码：`core/src/pro_export.cpp`、`core/include/lyriccore/{pro_export,model,paginate}.hpp`、
  `core/src/paginate.cpp`、`core/src/rtf.cpp`。

## 现状总览（pro_export.cpp 已有 / 缺）

已有：Presentation（1 application_info、2 uuid、3 name、8 background、12 cue_groups、13 cues）、
每页一个 slide action（Action 1 uuid、6 isEnabled、9 type=11、23 slide→SlideType 2 presentation
→PresentationSlide 1 base_slide→Slide 1 elements、5 background_color、6 size、7 uuid）、
文本元素（Graphics.Element 1 uuid、2 name、3 bounds、5 opacity、13 text；Text 3 attributes、
5 rtf_data、6 vertical_alignment=1、7 scale_behavior=1、9 is_superscript_standardized=1；
ElementWrap 1 element、4 info=3）、逐字拼音（`withPinyin` 时）、分组聚合。

缺（即本文四项）：① PresentationSlide.transition 从不写；② 媒体 action（type=2）从不写，
`ProOptions`/`Song`/`Page` 也没有媒体字段；③ 装饰元素一个都不写，没有主题/装饰选项；
④ 英文译文行不写——`paginate::fitBlock` 已支持 `withEnglish` 算高度，但
`exportPro` 调用时写死 `false`，`model::Line` 只有 `text`、无译文字段，`ProOptions` 无英文开关。
拼音已有但与对照版有多处数值差异（见 §4.4）。

## 先纠正样件分析文档的三处（重解析实测）

1. **label 在 slide action 上，不在 media action 上。** 分析文档写「媒体 action 带 label，
   slide action 无 label」，实测相反：带媒体的 cue 里，slide action（type=11）有
   `label.text` = 媒体名（如 `1_4945111437786745340`），media action（type=2）无 label、
   有 `name` = 同一媒体名。6 份共 9 个 label，全部在 slide action 上。
2. **Frame 描边宽是 10，不是 3。** 分析文档写「Frame 填充 alpha=0.5、描边开启（宽 3）」；
   实测 Frame 的元素级 `stroke.width=10`、`stroke.enable=true`（16 个 Frame 全同）。
   宽 3 是 Upper/Corner Line 的元素级 stroke.width（未启用，见 §3）。
3. **alpha≈0.7 的不是如鹿 Line，是歌词文本元素。** 分析文档写「如鹿 Line 填充 alpha≈0.7」；
   实测 Line 填充 alpha=1.0；alpha=0.698 的 14 个是《所有的荣耀》《圣灵》的 Text 歌词元素
   （元素级 fill.color.alpha，fill.enable 未写）。装饰元素里只有 Frame 是半透明（alpha=0.502）。
   另：装饰元素垂直对齐不是全为顶部——Upper/Corner Line 为 1（MIDDLE），Line/Frame 未写（0=TOP）。

---

## 1) 歌名页转场 transition

### 1.1 proto 字段（挂载点只有一个是对的）

挂载点：`presentationSlide.proto` — `PresentationSlide.transition = 5`
（路径：Cue 10 actions → Action 23 slide → SlideType 2 presentation → PresentationSlide 5 transition）。
不要写到：`presentation.proto` 的 `Presentation.transition = 18`（整份演示级，样件为空）、
`action.proto` 的 `Action.transition = 19`（TransitionType{1 transition_name, 2 transition}，
是独立的「转场 action」，样件未用）、`action.proto` 的 `MediaType.transition = 3`（媒体转场，样件未用）。

`effects.proto`：

| 消息 | 字段 | 类型 |
|---|---|---|
| Transition | 1 duration | double（秒） |
| Transition | 2 favorite_uuid | UUID{1 string} |
| Transition | 3 effect | Effect |
| Effect | 1 uuid | UUID |
| Effect | 2 enabled | bool |
| Effect | 3 name | string |
| Effect | 4 render_id | string（大写 GUID 形式） |
| Effect | 5 behavior_description | string |
| Effect | 6 category | string |
| Effect | 7 variables | repeated EffectVariable |
| EffectVariable | 1 name / 2 description | string |
| EffectVariable | oneof Type：3 int / 4 float / 5 color / 6 direction / 7 double | 子消息 |
| EffectFloat | 1 value / 2 default_value / 3 min / 4 max | float（wire type 5） |
| EffectDirection | 1 direction / 2 default_direction / 3 available_directions | enum / enum / uint32 |

**没有类型枚举。** 转场种类靠 `effect.name` + `effect.render_id`（+ category/behavior_description）标识，
`favorite_uuid` 是收藏预设的 UUID。EffectDirection 枚举是位掩码式：
NONE=0、TOP_LEFT=1、TOP=2、TOP_RIGHT=4、LEFT=8、CENTER=16、RIGHT=32、
BOTTOM_LEFT=64、BOTTOM=128、BOTTOM_RIGHT=256；available_directions=511 即九个方向全可用。

### 1.2 样件实测（五首歌歌名页 cue0 的 slide action，歌词页与读经全无）

| 歌 | duration | effect.name / behavior | category | render_id | favorite_uuid | variables |
|---|---|---|---|---|---|---|
| 所有的荣耀归于祢 | 1.0 | Door | Objects | DAA798F1-359A-46C3-AEC6-5C3DFE93635A | 22868f2c-49dd-4624-a216-7d3bb65d3467 | 无 |
| 圣灵请祢来 | 1.0337349 | Amoeba | Wipes | B5E9AD29-DCEC-4AD2-A78D-3C49A101E1D2 | 604643e7-3577-495b-a5df-fa5e9c5cfcb6 | Scale（float） |
| 如鹿切慕溪水 | 1.0 | Kaleidoscope Wipe | Objects | 5717B340-8ED9-457C-A6EE-74A8D2679E43 | 40b3794b-8666-40f0-b027-535e164a4c8f | 无 |
| 祢是用以色列赞美为宝座的 | 1.0 | Fly In | Movements | ADF02083-C3B8-4A47-BC9A-BA57A887C404 | 28d08e74-5e4c-4ef6-a039-a28d5e928ba8 | Direction（direction） |
| 哀哭变跳舞 | 1.0 | Fly In | Movements | ADF02083-C3B8-4A47-BC9A-BA57A887C404 | 28d08e74-5e4c-4ef6-a039-a28d5e928ba8 | Direction（direction） |

共同点：`effect.enabled=true`，`effect.name == effect.behavior_description`；
`effect.uuid` 每份文件各不相同（实例 UUID，导出时新生成即可），而 `render_id` 与
`favorite_uuid` 对同种转场跨文件一致（Fly In 两首完全相同）——即 render_id/favorite_uuid
是「预设身份」，照抄上表才能复现同一种转场，自己编 UUID 的 favorite 是否被
ProPresenter 认、是否回退默认，未验证（见 §5）。

variables 实测细节：

- Amoeba：1 个，name=`Scale`、description=`Size of the spread`、oneof=4 float，
  value=40.0、default_value=40.0、min=10.0、max=100.0（四个 float 全写）。
- Fly In：1 个，name=`Direction`、description=`Direction of Fly In`、oneof=6 direction，
  direction=16（CENTER）、default_direction=2（TOP）、available_directions=511。
- Door / Kaleidoscope Wipe：variables 为空（字段不出现）。

### 1.3 对照版脚本做法

`build.py` **不构造转场**：整份 Presentation 解析后只替换每页 slide 的 elements，
transition（连同 notes、template_guidelines、媒体 action）原样继承；
`verify.py` 只断言转场名还在。`build_dujing.py` 同理（deepcopy 原 cue 的 slide action，
读经本来就没有转场）。即对照版没有可抄的「从零写转场」代码，Qt 版须按 §1.1/1.2 从零写。

### 1.4 补齐要点

- 只在歌名页（`page.isTitlePage`）的 PresentationSlide 写 field 5；歌词页不写（不是写空消息）。
- 预设表至少含上表 4 种（name/category/render_id/favorite_uuid/variables 模板）；
  duration 默认 1.0（Amoeba 的 1.0337349 是该文件个别值，不必照抄）。
- `ProOptions` 需新增转场选择（种类+时长，含「无」）；effect.uuid 用现有 UuidSource 新生成。

---

## 2) 媒体引用 action

### 2.1 proto 结构（action.proto + graphicsData.proto + url.proto + fileProperties.proto）

```
Cue (cue.proto) 10 actions (repeated Action), 12 isEnabled
└─ Action (action.proto)
   ├─ 1 uuid, 2 name（媒体名，无扩展名；音频带 .wav）, 6 isEnabled=true,
   │  9 type=2 (ACTION_TYPE_MEDIA；slide 是 11)
   └─ 20 media (MediaType)
      ├─ 5 element (Media, graphicsData.proto)
      │  ├─ 1 uuid
      │  ├─ 2 url (URL, url.proto)：1 absolute_string（D:\... 绝对路径）,
      │  │     3 platform=2 (PLATFORM_WIN32),
      │  │     4 local (LocalRelativePath)：1 root=10 (ROOT_SHOW), 2 path="Media/Assets/<文件名>"
      │  ├─ 3 metadata (Media.Metadata)：5 format（"h264" / "pcm_s24le"）；
      │  │     音频另有 1 manufacture_name（文件名）, 4 artist
      │  └─ oneof TypeProperties：4 audio / 5 image / 6 video / 7 live_video / 8 web_content
      │     ├─ 6 video (VideoTypeProperties)
      │     │  ├─ 1 drawing (DrawingProperties)：5 natural_size{1 width,2 height}=1920×1080,
      │     │  │     11 selected_effect_preset_uuid="00000000-0000-0000-0000-000000000000",
      │     │  │     14 crop_insets（空消息，出现但全零）, 15 alpha_type=1 (ALPHA_TYPE_STRAIGHT,
      │     │  │     alphaType.proto)；1 scale_behavior 未写（默认 FIT）
      │     │  ├─ 2 audio (AudioProperties)：1 volume=1.0
      │     │  ├─ 3 transport (TransportProperties)：1 play_rate=1.0, 3 out_point=时长,
      │     │  │     9 should_fade_in=true, 10 should_fade_out=true, 11 end_point=时长,
      │     │  │     12 playback_behavior=1 (LOOP), 14 times_to_loop=1, 15 retrigger=3 (AUTOMATIC)；
      │     │  │     2 in_point、7/8 fade_*_duration、13 loop_time 未写
      │     │  ├─ 4 video (VideoProperties)：1 frame_rate（24.0 或 30.0）, 3 thumbnail_position=-1.0
      │     │  └─ 5 file (FileProperties)：1 local_url = 与 element.url 完全相同的 URL 消息
      │     └─ 4 audio (AudioTypeProperties)
      │        ├─ 1 audio：1 volume=1.0, 2 audio_channels（2 条：{outputs:[{}]} 与
      │        │     {1 index=1, 5 outputs:[{2 channel_index=1}]}；Channel 字段 1 index/5 outputs,
      │        │     Output 字段 2 channel_index）
      │        ├─ 2 transport：同上，但 12 playback_behavior 未写（音频不循环的默认）
      │        └─ 3 file：1 local_url 同上
      └─ oneof MediaType：6 image / 7 video / 8 audio / 9 live_video（均为空消息，
            只作类型标记；样件 9 视频写 7、1 音频写 8）
```

MediaType 其余字段样件全部未写：1 transition_duration、2 selected_effect_preset_uuid、
3 transition、4 effects、10 layer_type（默认 0=BACKGROUND，即背景层）、
11 always_retrigger、12 markers。Action 其余字段（3 label、4 delay_time、8 duration 等）
media action 上未写；label 在同 cue 的 slide action 上（见开头纠正 1）：
`Action.Label{2 text=媒体名}`（3 color 未写）。注意 Label 没有 field 1。

### 2.2 样件实测

- 挂法：五首歌只在歌名页 cue0 挂 1 个背景视频；读经每页各挂 1 个，cue0 另加
  倒计时视频 + 音频。cue 内 action 顺序：slide action 在前，media action 在后
  （读经 cue0：slide、倒计时视频、音频）。
- 视频（9 个）：natural_size 全 1920×1080；时长 out_point=end_point：五首歌背景
  10.0416669（24fps）、读经背景 10.0（30fps）、倒计时 335.0（30fps）；
  volume=1.0、淡入淡出 true、LOOP、times_to_loop=1、retrigger=3（AUTOMATIC）。
  分析文档说的「playback_behavior=1、retrigger=3」即 transport 的 12/15。
- 音频（1 个）：out=end=325.519989、淡入淡出 true、times_to_loop=1、retrigger=3、
  playback_behavior 未写、metadata 带 manufacture_name/artist/format=pcm_s24le。
- 路径双写：`element.url` 与 `video.file.local_url`（或 audio.file.local_url）内容完全一致，
  都是 absolute_string（`D:\...\Media\Assets\<文件名>`）
  + platform=2 + local{root=10, path=`Media/Assets/<文件名>`}。本体不在 .pro 内。
- `Action.name` 与 slide action 的 `label.text` 同值：视频为去扩展名文件名
  （如 `1_4945111437786745337`），音频为带 `.wav` 的全名（不一致，照实记录）。

### 2.3 对照版脚本做法

`build.py` 不构造媒体：整份继承（同 §1.3）。`build_dujing.py` 是 deepcopy 原 cue 的
type=2 action 搬到新 cue（`media_actions()`），并把 media action 排在 slide action
**之前**——与样件原顺序（slide 在前）相反，Qt 版应按样件顺序 slide→media。

### 2.4 补齐要点

- 数据模型需新增媒体引用（至少：绝对路径、相对 path、种类 video/audio、时长、
  帧率、natural_size、format）；这些元数据样件里是 ProPresenter 探测文件后写入的，
  工具若只拿到路径、探不到时长/帧率，写什么值未验证（见 §5）——out_point/end_point
  写错是否影响 loop 行为须真机验。
- 默认挂法照样件：只挂歌名页 cue，slide action 后追加 media action，
  并给 slide action 加 `label{2 text=媒体名}`；直接跳歌词页无背景的风险照旧提示用户。
- layer_type 不写（默认背景层）；MediaType 的 oneof 空消息（7 video / 8 audio）必须写，
  否则类型不明。

---

## 3) 装饰元素（竖线 / 横线 / 四角线 / Frame）

### 3.1 proto 字段（graphicsData.proto + slide.proto）

装饰元素与文本元素同为 `Slide.Element`（slide.proto：1 element、4 info、9 text_scroller），
区别在 info 与填充/描边：

| 字段 | 说明 |
|---|---|
| Slide.Element 4 info | 装饰=1（INFO_IS_TEMPLATE_ELEMENT）；文本=3（1\|2）；读经纯文本=2 |
| Slide.Element 9 text_scroller | 样件全有：2 scroll_rate=0.5、3 should_repeat=true、4 repeat_distance=各异；1 should_scroll 未写（不滚） |
| Graphics.Element 1 uuid / 2 name | name 即 Upper Line / Line / Top Corner Line 等 |
| Graphics.Element 3 bounds | Rect{1 origin{1 x,2 y}, 2 size{1 width,2 height}}，double |
| Graphics.Element 4 rotation | double，度；横线靠旋转 90° 实现（见下） |
| Graphics.Element 5 opacity | 1.0 |
| Graphics.Element 8 path | Path{1 closed=true, 2 points×4（(0,0)(1,0)(1,1)(0,1)，BezierPoint{1 point,2 q0,3 q1} 同值）, 3 shape{1 type=1 TYPE_RECTANGLE}} |
| Graphics.Element 9 fill | Fill{1 color（oneof）, 4 enable}；Color{1 red,2 green,3 blue,4 alpha} float |
| Graphics.Element 10 stroke | Stroke{2 width, 3 color, 5 enable}（1 style 未写=SOLID） |
| Graphics.Element 11 shadow | Shadow{2 angle, 3 offset, 4 radius, 5 color, 6 opacity, 7 enable} |
| Graphics.Element 12 feather | Feather{2 radius}（1 style、3 enable 多数未写） |
| Graphics.Element 13 text | 样件装饰元素也带完整 Text（attributes+rtf_data，RTF 无可见文字，字体为主题字体）；14 text_line_mask 也在 |
| Text 6 vertical_alignment | Upper/Corner=1；Line/Frame 未写（0） |
| Text 7 scale_behavior | 装饰全未写（0=NONE）；文本铁律的 1 不适用于装饰 |

旋转语义（关键）：bounds 是未旋转的框，rotation 绕框中心转。所以
Upper Line bounds 是 5.333 宽 × 823 高的竖条、rotation=90 后视觉为长 823、厚 5.333 的**横线**，
视觉位置由 bounds 中心决定；如鹿 Line bounds 261 宽 × 6.707 高、rotation=270，
视觉为长 261、厚 6.707 的**竖线**。写 bounds 时必须按未旋转框算，再配 rotation。

### 3.2 样件实测（1280×720 画布；均为用户调整后数值，非主题默认）

| 类型 | 出现 | bounds（origin; size） | rotation | fill | stroke（元素级） | shadow / feather |
|---|---|---|---|---|---|---|
| Upper Line（横线×2/页） | 圣灵 7 页×2 | 歌名页 size 5.333×655.529，歌词页 5.333×823.131；origin.x≈637.263（中心 x≈639.93）；origin.y 逐页微调（歌词页上/下两条中心 y 约 195–215 / 505–526） | 90 | color 白 alpha=1，enable=true | width=3，color 白，enable 未写（不描边） | angle=315、offset=5、radius=5、opacity=0.75、enable 未写；feather.radius=0.05 |
| Line（竖线×1/页） | 如鹿 9 页 | 歌名页 (96.343,357.0; 143.315×6.0)，歌词页 (37.646,363.365; 261.414×6.707)，cue2 微调 (38.354,369.729)；中心 x≈168、中心 y≈366.7 | 270 | 白 alpha=1，enable=true | width=1，color 黑，enable 未写 | radius=20、opacity=0.35（angle/offset 未写）；feather 空 |
| Corner Line×4/页 | 所有的荣耀 7 页 | size 全 5.333×120；Top (167.778,163.111) rot=90、Left (110.444,220.444) rot 未写、Right (1157.778,372.889) rot 未写、Bottom (1099.778,430.222) rot=90；每页完全一致 | 90/0/0/90 | 白 alpha=1，enable=true | width=3，color 白，enable 未写 | 同 Upper Line（315/5/5/0.75，feather 0.05） |
| Frame（边框×1/页） | 宝座、哀哭各 8 页 | (34,34; 1212×652)，即四边各留 34；每页完全一致 | 未写 | color 黑 alpha=0.502，**enable 未写** | **width=10，color 白，enable=true** | angle=315、offset=5.657、opacity=0.333（radius 未写）；feather 空 |

元素顺序（slide.elements 内）：圣灵 [Upper, Upper, Text]、如鹿 [Lyrics, Line]、
所有的荣耀 [Text, Top, Left, Right, Bottom]、宝座/哀哭 [Lyrics, Frame]——
即装饰与文本的先后各主题不同，没有统一规则；对照版把装饰整体放在文本之前。

### 3.3 对照版脚本做法（build.py，s=H/720，total=文本整块高，top=(H−total)/2，bottom=top+total）

装饰元素 deepcopy 原样保留，只改 bounds（rotation/fill/stroke/shadow/feather/text 全不动）：

- **Upper Line（横线）**：两条分别居中于 `cy=top−28s` 与 `cy=bottom+28s`；
  bounds.size 改为 5s 宽 × 900s 高（视觉长 900s、厚 5s），
  origin=(W/2−2.5s, cy−450s)。原 rotation=90 保留。注意长度写死 900s，不随文本宽。
- **Line（竖线）**：bounds.size.width 改为 `total`（视觉竖线长=文本整块高），
  origin.x=原中心x−total/2，origin.y=H/2−原高/2；厚度（size.height）与 rotation=270 不动。
  这是「竖线=块高」铁律的出处。
- **Corner Line（四角线）**：L=150s、厚 th=5.333s；left=90s、right=W−90s、
  rt=top−30s、rb=bottom+30s；四条中心分别为 Top(left+L/2, rt)、Left(left, rt+L/2)、
  Right(right, rb−L/2)、Bottom(right−L/2, rb)；bounds.size 一律 th×L
  （Top/Bottom 靠原 rotation=90 变横线，Left/Right 为竖线），origin=中心−size/2。
  即四角线包住文本块：横向边在 left/right、纵向边在文本块上下各外扩 30s。
- **Frame**：**build.py 不处理**，原样保留 (34,34;1212×652)——Frame 不随文本块走，
  是固定画布边框。对照版五首歌里宝座/哀哭即如此（用户已验收的版本）。
- `build_dujing.py` 无装饰处理（读经无装饰元素）。

### 3.4 补齐要点

- Qt 版从零写装饰时，每种至少要写：uuid/name/bounds/rotation/opacity=1/path（矩形四点）/
  fill/stroke/shadow/feather，ElementWrap info=1。Text 子消息样件里有但无可见文字，
  省略是否影响 ProPresenter 识别为模板元素，未验证（见 §5）；稳妥做法是照样件写一个
  空文本 Text（attributes 用当前字体、rtf 为空文本 RTF、vertical_alignment 按类型），真机验后定。
- 随文本块计算照 §3.3 三式（横线 cy=top−28s/bottom+28s 长 900s 厚 5s；
  竖线长=total；四角 L=150s、left/right=90s/W−90s、上下外扩 30s、厚 5.333s），
  全部乘 s=H/720。Frame 若要做，照样件固定内缩 34×(W/1280) / 34×s、fill 黑 alpha=0.502
  且 enable 不写、stroke 白宽 10s enable=true；「Frame 随块高」无样件/脚本依据，
  不要自创公式（与铁律「装饰线长度须随文本块高度走」的关系：该铁律在对照版只落实到
  线/四角，Frame 是画布边框，用户验收版即固定）。
- 主题选择（哪首歌用哪种装饰）样件里是逐歌不同的，`ProOptions` 需新增装饰样式选项
  （无/横线/竖线/四角/Frame），默认无。

---

## 4) 英文译文行与逐字拼音布局

### 4.1 proto 字段

与中文行同为文本元素，无专用字段：Graphics.Element 2 name（对照版用 `Pinyin`/`English`，
中文 `Lyrics`、歌名页同名）、3 bounds、13 text；Text 3 attributes、5 rtf_data、
6 vertical_alignment=1、7 scale_behavior=1（展开以适应文本，拼音/英文/中文全写 1）；
Attributes 1 font{1 name,2 size,8 bold,9 family,10 face}、2 capitalization=0（必须清掉
ALL_CAPS，否则拼音/英文全大写）、3 text_solid_fill、6 paragraph_style{1 alignment=2 CENTER,
5 line_height_multiple=1.0, 8 line_spacing=0}、7 kerning、11 stroke_width、12 stroke_color、
13 custom_attributes{1 range, 12 original_font}；ElementWrap 4 info=3。
RTF 同中文：扩展色表按该元素真实文字色/描边色、背景透明、`\cb3` 后分隔空格（防首词被吃）。

### 4.2 对照版实测参数（build.py，720 高基准，s=H/720）

| 项 | 歌词页 | 歌名页 |
|---|---|---|
| 中文字号 zh | 84s | 单行 110s / 多行 92s |
| 拼音字号 pin | 34s（pin/zh=0.405） | 36s |
| 英文字号 en | 42s（en/zh=0.5） | 48s |
| 拼音框高 | pin×1.32 | 同左 |
| 中文框高 | zh×1.16 | 同左（按 zh_size 算，不按 shrink 后 zh_actual） |
| 英文框高 | en×1.38 | 同左 |
| 层间隙 | 拼音→中文 +2s，中文→英文 +4s | 同左 |
| 行间隙 gap | 26s | 26s |
| 单行块高 bh | pin×1.32+zh×1.16+en×1.38+10s | 同式代入歌名页字号 |
| 整块 total | bh×行数+gap×(行数−1)，top=(H−total)/2 垂直居中 | 同左 |
| 横向 | x=70s，w=W−140s（中文/英文同框） | 同左 |

注意 bh 里的 +10s 与实际逐行推进（pin 框+2s+zh 框+4s+en 框+gap）差 4s/行：
total 比实际占用高 4s×行数，整块略偏上、装饰的 bottom 略偏下，是对照版现状，
Qt 版若照抄公式须连这个偏差一起抄或明确修正并真机比对，不要默默改。

字体/颜色/描边（拼音、英文）：font name=`MicrosoftYaHei-Bold`、family=`Microsoft YaHei`、
face=`Bold`、bold=true；拼音色金 (1.0,0.835,0.31)、描边色 (0.25,0.16,0)；
英文色浅蓝 (0.68,0.905,1.0)、描边色 (0,0.12,0.25)；描边宽均 1.5s；kerning=0；
capitalization=0；shadow.enable=false。中文保留原字体/填充（含渐变两处写）/描边色，
描边宽按 zh_actual/原字号等比，kerning 沿用原值，shadow 跟原文件。
英文文本首字母大写由译文数据本身保证（脚本 T 表），不是靠 capitalization。

逐字拼音定位（build.py）：按中文行逐字算字宽 cw——汉字 cw=zh_actual+kerning，
空格 cw=zh_actual×0.32（其余字符也按 zh_actual+kerning 计宽但不放拼音）；
整行宽=sum(cw)，起点 cx=W/2−整行宽/2 逐字推进；每个汉字上方放一个 Pinyin 元素，
bounds=(cx−8s, y, cw+16s, pin×1.32)，居中对齐即拼音居中于该汉字；
音节字号 ps=min(pin, (cw−2)/(len(音节)×0.60))，长音节自动缩，无下限。
zh_actual/en_actual 由 fit_size 估宽 shrink：汉字按 1.02em、ASCII 按 0.54em 估宽，
超 w 时字号每次 −2，下限 26（不乘 s）。拼音带调（pypinyin TONE + 祢=nǐ、宿=sù 覆盖
+ 一/不变调），与 Qt 版 pinyin 模块规则一致。

`build_dujing.py` 是另一套小字号参数（zh=56/pin=28/en=34、gap=30、x=60/w=1160、
拼音框 cx−6/cw+12、非汉字宽：空格 0.32zh、• 0.45zh、ASCII 0.55zh），
读经专用，不作为歌词导出基准；但其 bh 公式同为 pin×1.32+zh×1.16+en×1.38+10。

### 4.3 现状代码（pro_export.cpp + paginate.cpp）与对照版的差异

- 英文行：完全没有（见总览）。`fitBlock` 的英文比例已对：en=zh×42/84、框高 en×1.38。
- 中文基准：`exportPro` 传给 fitBlock 的是 zhSize×0.84（即 720 高时 84），与对照版一致；
  但 fitBlock 会为入画布自动 shrink（下限 26），对照版不 shrink 整块、只 shrink 单行 zh/en。
- 框高倍数：中文现用 1.15（fitBlock 与导出一致），对照版 1.16；拼音 1.32 一致。
- 层间隙：现代码拼音框后直接接中文框（+0），对照版 +2s；fitBlock 块高也不含 2s/4s。
  行间隙现为 zh×26/84（随 shrink 后字号），对照版固定 26s。
- 拼音定位：现代码 cellW=min(boxW/汉字数, zh×1.02)、整行按汉字数居中，
  不计空格/标点/kerning 的占宽，bounds 宽=cellW（对照版 cw+16s、x 左移 8s）；
  缩字号公式为 pinSize 每次 −2、下限 12、估宽 `音节UTF-8字节数×pinSize×0.55>cellW`
  （带调音节字节数>字符数，估宽偏大），对照版为闭式 min(pin,(cw−2)/(字符数×0.60)) 无下限。
- 拼音样式：现代码用 `opt.fontName/fontFamily`（默认 Microsoft YaHei、无 -Bold 后缀）、
  face 写死 "Bold" 但 Font 8 bold 未写、描边色用 `opt.strokeColor`（默认黑，
  对照版深棕 (0.25,0.16,0)）、金色 (1,0.835,0.31) 一致、描边宽 1.5s 一致；
  capitalization 未写（默认 0，效果同对照版显式 0）；shadow 未写。
- 歌名页：现代码字号 120s、框高 ×1.38、无拼音/英文；对照版 110s/92s + 拼音 36s + 英文 48s。
- 横向：现代码 marginX=70×(W/1280)、boxW=W−2×marginX；对照版 x=70s、w=W−140s
  （s 按高算）。1280×720 时两者同为 70/1140；非 16:9 画布时不同，须定一种。

### 4.4 补齐要点

- 模型：`Line` 增加译文（或 Page 增加与 lines 平行的 translations），
  `ProOptions` 增加 withEnglish（及歌名页是否带拼音/英文）；exportPro 把 fitBlock 的
  withEnglish 传真值，并按 §4.2 逐行写 Pinyin→Lyrics→English 三层、层间 +2s/+4s。
- 数值照 §4.2 表；中文框高 1.15→1.16、层间隙、拼音定位/缩字号公式与对照版对齐时，
  同步改 fitBlock 块高公式（含 +10s 偏差的取舍，见 §4.2 注意）并更新单测期望。
- 拼音/英文字体固定 MicrosoftYaHei-Bold/Microsoft YaHei/Bold + Font 8 bold=true，
  颜色/描边色照 §4.2，不跟随 opt 的中文字体/描边色（除非用户另行指定）。

---

## 5) 未验证项（补齐时须真机/实测确认，不要当已定）

1. 转场 favorite_uuid/render_id 照抄样件预设表是否被 ProPresenter 21.4.2 原样接受
   （对照版是继承、未从零写过）；自编 favorite_uuid 的后果未知。
2. 媒体元数据（时长/帧率/natural_size/format）探不到时写占位值的影响；
   out_point/end_point 与真实时长不一致时 loop/淡出行为未知。
3. 装饰元素省略 Text 子消息、或写空文本 Text，是否仍被识别为模板装饰元素；
   info=1 与 info=3 对装饰的可编辑性影响。
4. Frame 固定边框在非 1280×720 画布的内缩换算（34 按宽还是按高缩放）无样件依据。
5. 英文行加入后整块 shrink 策略（fitBlock 自动缩 vs 对照版不缩）与分页的联动，
   以及 §4.2 的 +10s 偏差修正与否，须出样件真机比对后定。
