//! What things are called: the game's text units grouped by what they hold, their tables and
//! fields in words (the game's own names stay visible, smaller, for whoever reads the source).

pub struct Section {
    pub title: &'static str,
    pub units: &'static [(&'static str, &'static str)], // (unit, title)
}

pub const SECTIONS: &[Section] = &[
    Section {
        title: "Items and equipment",
        units: &[("itemtbl", "Items"), ("equiptbl", "Equipment"), ("charitem", "Starting items"), ("fetbl", "Equipment lists")],
    },
    Section {
        title: "Characters and battle",
        units: &[
            ("chartbl", "Characters"),
            ("LvUpPar", "Level-up gains"),
            ("skilltbl", "Skills"),
            ("enemytbl", "Enemies"),
            ("enelist", "Enemies by area"),
            ("bosstbl", "Bosses"),
            ("BossSkilltbl", "Boss skills"),
        ],
    },
    Section {
        title: "Shops, trades and treasure",
        units: &[("shoplist", "Shops"), ("tradelst", "Trading"), ("itemlist", "Treasure chests and idols"), ("trapitemlist", "Area items and traps")],
    },
    Section {
        title: "The World",
        units: &[("world_man", "Chaos Gate words and areas"), ("loaddisp", "Towns and servers"), ("npctbl", "NPCs"), ("gimtbl", "Objects")],
    },
    Section {
        title: "Story and dialogue",
        units: &[
            ("evmsg", "Event dialogue"),
            ("strmsg", "Cutscene dialogue"),
            ("msgtbl", "Town and field talk"),
            ("spcchat", "Party chat"),
            ("rtownnpc", "Passers-by in town"),
            ("mailtbl", "Mail"),
            ("mailtblp", "Mail (Parody Mode)"),
            ("bbsmsg", "Board"),
            ("bbsmsgP", "Board (Parody Mode)"),
        ],
    },
    Section {
        title: "Menus and screens",
        units: &[("menumsg", "Menus"), ("book", "Grunty book and records"), ("srdata", "Credits")],
    },
];

pub fn unit_title(unit: &str) -> String {
    for s in SECTIONS {
        if let Some((_, t)) = s.units.iter().find(|(u, _)| *u == unit) {
            return (*t).to_owned();
        }
    }
    humanize(unit)
}

/// The units no section names (a newer game data layout): listed under "Other".
pub fn other_units<'a>(all: impl Iterator<Item = &'a String>) -> Vec<String> {
    all.filter(|u| !SECTIONS.iter().any(|s| s.units.iter().any(|(n, _)| n == u))).cloned().collect()
}

const ITEM_TABLES: &[(&str, &str)] = &[
    ("itemTblR", "Recovery items"),
    ("itemTblD", "Scrolls"),
    ("itemTblU", "Books"),
    ("itemTblX", "Special items"),
    ("itemTblT", "Dolls and cards"),
    ("itemTblE", "Key items"),
    ("equipmentHeadTbl", "Head"),
    ("equipmentBodyTbl", "Body"),
    ("equipmentArmTbl", "Hands"),
    ("equipmentLegTbl", "Legs"),
    ("equipmentWeapon1Tbl", "Twin Blade weapons"),
    ("equipmentWeapon2Tbl", "Blademaster weapons"),
    ("equipmentWeapon3Tbl", "Heavy Blade weapons"),
    ("equipmentWeapon4Tbl", "Heavy Axeman weapons"),
    ("equipmentWeapon5Tbl", "Long Arm weapons"),
    ("equipmentWeapon6Tbl", "Wavemaster weapons"),
    ("playerDefaultItemList", "Kite's items at the start"),
    ("playerDefaultImportantItemList", "Kite's key items at the start"),
    ("spcDefaultItemList", "Party members' items at the start"),
    ("charTbl", "Party members"),
    ("LevelUpParamTbl", "Gains per level"),
    ("skillTbl", "Skills"),
    ("enemyTbl", "Enemies"),
    ("ccEntryRaceTbl", "Enemy races"),
    ("bossTbl", "Bosses"),
    ("BossSkillTbl", "Boss skills"),
    ("ccEnemyListInfo", "Area lists"),
    ("spcTradeRateTbl", "Party members' trade rates"),
    ("npcTradeRateTbl", "NPCs' trade rates"),
    ("spcDefTradeList", "Party members' trade goods"),
    ("npcDefTradeList", "NPCs' trade goods"),
    ("tpcTradeList", "Traders' goods"),
    ("dungeonData", "Dungeon sizes"),
    ("eventAreaInfo", "Story areas"),
    ("eventAreaCCS", "Story area models"),
    ("FIELDINFO", "Field models"),
    ("FIELDINFO2", "Field models (2)"),
    ("DungeonName", "Dungeon names"),
    ("DungeonName2", "Dungeon names (2)"),
    ("TownCCS", "Town models"),
    ("TownDCCS", "Town models (detail)"),
    ("tobjName", "Town objects"),
    ("townNameTbl", "Towns"),
    ("serverNameTbl", "Servers"),
    ("npcTbl", "NPCs"),
    ("gimmickTbl", "Objects"),
    ("MailTbl", "Mail"),
    ("ReMail", "Replies"),
    ("MailTblp", "Mail"),
    ("ReMailp", "Replies"),
    ("bbsMsgTbl", "Posts"),
    ("bbsThreadTbl", "Threads"),
    ("bbsMsgTblP", "Posts"),
    ("bbsThreadTblP", "Threads"),
    ("rtpcChatTbl", "Anyone"),
    ("rtpcChatTblWeapon", "At the weapon shop"),
    ("rtpcChatTblMagic", "At the magic shop"),
    ("rtpcChatTblItem", "At the item shop"),
    ("rtpcChatTblElf", "At the elf"),
    ("rtpcChatTblRecord", "At the save point"),
    ("rtpcChatTblGate", "At the Chaos Gate"),
];

const SERVERS: [&str; 5] = ["Delta", "Theta", "Lambda", "Sigma", "Omega"];

/// A table's title. The game's name is shown beside it.
pub fn table_title(table: &str) -> String {
    if let Some((_, t)) = ITEM_TABLES.iter().find(|(n, _)| *n == table) {
        return (*t).to_owned();
    }
    let parody = table.ends_with('p') && (table.starts_with("evMsg") || table.starts_with("strMsg") || table.starts_with("pcMsg"));
    let base = if parody { &table[..table.len() - 1] } else { table };
    let suffix = if parody { " (Parody Mode)" } else { "" };
    let digits = |s: &str| s.chars().filter(char::is_ascii_digit).collect::<String>();
    // Lists per server and area: ...List<server><n>.
    for (prefix, what) in [
        ("ItemBoxList", "Chests"),
        ("DangerItemBoxList", "Trapped chests"),
        ("SukaItemBoxList", "Empty chests"),
        ("idolItemList", "Idols"),
        ("idolSubItemList", "Idols (rare)"),
        ("areaItemList", "Items on the ground"),
        ("enemyList", "Enemies"),
        ("itemShopItemList", "Item shop"),
        ("equipShopItemList", "Weapon and armour shop"),
        ("magicShopItemList", "Magic shop"),
    ] {
        if let Some(rest) = base.strip_prefix(prefix) {
            let town = rest.starts_with('_'); // (shops: _01.._05, a town each, Delta's first)
            let d = digits(rest);
            return match d.len() {
                0 => format!("{what} (fallback){suffix}"),
                _ if town => format!("{what}: {} Server{suffix}", SERVERS.get(d.parse::<usize>().unwrap_or(9).wrapping_sub(1)).unwrap_or(&"?")),
                1 => format!("{what}: {} Server{suffix}", SERVERS.get(d[..1].parse::<usize>().unwrap_or(9)).unwrap_or(&"?")),
                _ => {
                    let s: usize = d[..1].parse().unwrap_or(9);
                    format!("{what}: {} Server, level band {}{suffix}", SERVERS.get(s).unwrap_or(&"?"), &d[1..])
                }
            };
        }
    }
    if let Some(n) = base.strip_prefix("word_") {
        let col = match &n[..1] { "a" => "first", "b" => "second", _ => "third" };
        return format!("Gate words, {col} column: {} Server", SERVERS.get(n[1..].parse::<usize>().unwrap_or(9).wrapping_sub(1)).unwrap_or(&"?"));
    }
    if let Some(n) = base.strip_prefix("evMsgM") {
        return format!("Main story event {n}{suffix}");
    }
    if let Some(n) = base.strip_prefix("evMsgS") {
        return format!("Side event {n}{suffix}");
    }
    if let Some(n) = base.strip_prefix("strMsg") {
        return format!("Cutscene {n}{suffix}");
    }
    if let Some(n) = base.strip_prefix("pcMsg") {
        return format!("Player character talk {}{suffix}", n.replace('_', "-"));
    }
    if let Some(n) = base.strip_prefix("g_srData") {
        return format!("Credits: {}", humanize(n));
    }
    humanize(base) + suffix
}

/// camelCase and snake_case names in words: "chatCmdAcceptMessages" -> "Chat cmd accept messages".
pub fn humanize(name: &str) -> String {
    let mut words: Vec<String> = Vec::new();
    let mut cur = String::new();
    let chars: Vec<char> = name.chars().collect();
    for (i, &c) in chars.iter().enumerate() {
        let boundary = c == '_'
            || (c.is_uppercase() && i > 0 && (chars[i - 1].is_lowercase() || chars.get(i + 1).is_some_and(|n| n.is_lowercase()) && chars[i - 1].is_uppercase()))
            || (c.is_ascii_digit() && i > 0 && !chars[i - 1].is_ascii_digit())
            || (!c.is_ascii_digit() && i > 0 && chars[i - 1].is_ascii_digit());
        if boundary && !cur.is_empty() {
            words.push(std::mem::take(&mut cur));
        }
        if c != '_' {
            cur.push(c);
        }
    }
    if !cur.is_empty() {
        words.push(cur);
    }
    let mut out = String::new();
    for (i, w) in words.iter().enumerate() {
        if i > 0 {
            out.push(' ');
        }
        let lower = if w.chars().all(|c| c.is_uppercase()) && w.len() > 1 { w.clone() } else { w.to_lowercase() };
        if i == 0 {
            let mut cs = lower.chars();
            out.extend(cs.next().map(|c| c.to_ascii_uppercase()));
            out.extend(cs);
        } else {
            out.push_str(&lower);
        }
    }
    out
}

/// A field's label and what it means.
pub fn field(key: &str) -> (String, Option<&'static str>) {
    let (label, help): (&str, Option<&str>) = match key {
        "name" => ("Name", None),
        "ccsname" => ("Model file", Some("The model file it's drawn with (in the game data's folders).")),
        "auraSW" => ("Aura", Some("-1: none.")),
        "code" => ("Code", Some("The item's code: a letter for its kind and its number.")),
        "level" => ("Level", None),
        "skillID" => ("Skills", Some("The skills it gives (-1: none).")),
        "price" => ("Price (GP)", Some("What shops ask for it; they pay half.")),
        "str" => ("Description", None),
        "elm" => ("Stats", None),
        "battleAbility" => ("Battle", None),
        "pAtk" => ("Physical attack", None),
        "pDef" => ("Physical defence", None),
        "pHit" => ("Physical accuracy", None),
        "pEva" => ("Physical evasion", None),
        "mAtk" => ("Magic attack", None),
        "mDef" => ("Magic defence", None),
        "mHit" => ("Magic accuracy", None),
        "mEva" => ("Magic evasion", None),
        "attribute" => ("Elements", Some("Resistance to each element (higher: less damage).")),
        "soil" => ("Earth", None),
        "water" => ("Water", None),
        "fire" => ("Fire", None),
        "wind" => ("Wood", None),
        "thunder" => ("Thunder", None),
        "dark" => ("Darkness", None),
        "tolerance" => ("Resistances", None),
        "spirit" => ("Spirit", Some("Resistance to conditions of the mind (sleep, confusion, charm).")),
        "body" => ("Body", Some("Resistance to conditions of the body (poison, paralysis).")),
        "beff" => ("Added effects", None),
        "drainHP" => ("Life drain", None),
        "drainSP" => ("Skill drain", None),
        "critical" => ("Critical hit", None),
        "dying" => ("Death", None),
        "invincible" => ("No damage", None),
        "maxHP" => ("Max HP", None),
        "maxSP" => ("Max SP", None),
        "maxPP" => ("Protect points", Some("Protect Break: -1, none.")),
        "pDefPP" => ("Physical protect", None),
        "mDefPP" => ("Magic protect", None),
        "item" => ("Dropped items", None),
        "Exdefense" => ("Extra defence", None),
        "param" => ("Stats", None),
        "base" => ("Basics", None),
        "type" => ("Kind", None),
        "id" => ("Number", None),
        "exp" => ("EXP", Some("Experience it gives (enemies) or has (party).")),
        "gold" => ("GP", None),
        "height" => ("Height", Some("In the game's units: Kite is about 160.")),
        "width" => ("Width", None),
        "msg" => ("Dialogue table", None),
        "entry" => ("How it appears", None),
        "exist" => ("Present", None),
        "func" => ("Behaviour", None),
        "esize" => ("Entry size", None),
        "anm" => ("Animations", None),
        "clut" => ("Colours (palette)", None),
        "fileList" => ("Files", None),
        "category" => ("Category", None),
        "filename" => ("Effect file", None),
        "atk" => ("Power", None),
        "hit" => ("Accuracy", None),
        "condition" => ("Condition", Some("The condition it inflicts or cures.")),
        "triggerRange" => ("Reach", Some("How near the target must be, in the game's units.")),
        "targetRange" => ("Area", Some("The radius it hits around the target.")),
        "targetType" => ("Targets", None),
        "cost" => ("SP cost", None),
        "dmgRate" => ("Damage (%)", None),
        "NO" => ("Number", None),
        "reFlg" => ("Answered", None),
        "mailFlg" => ("State", None),
        "title" => ("Subject", None),
        "from" => ("From", None),
        "fromNO" => ("Sender number", None),
        "lines" => ("Text", None),
        "replies" => ("Replies", None),
        "dateindex" => ("Date", None),
        "transname" => ("Posted by", None),
        "mode" => ("Box", Some("How the message box looks.")),
        "word" => ("Word", None),
        "ID" => ("Number", None),
        "pri" => ("Weight", None),
        "fieldType" => ("Field type", Some("255: any.")),
        "dungeonSize" => ("Dungeon size", None),
        "weather" => ("Weather", Some("255: any.")),
        "ground" => ("Ground", Some("255: any.")),
        "object" => ("Objects", Some("255: any.")),
        "areaLevel" => ("Area level", Some("255: any.")),
        "enemyOfs" => ("Enemy level change", Some("255: none.")),
        "itemOfs" => ("Item level change", Some("255: none.")),
        "circleOfs" => ("Portal level change", Some("255: none.")),
        "wordA" => ("First word", None),
        "wordB" => ("Second word", None),
        "wordC" => ("Third word", None),
        "server" => ("Server", None),
        "x" => ("Across", None),
        "y" => ("Down", None),
        _ => return (humanize(key), None),
    };
    (label.to_owned(), help)
}

/// Why a field can't be edited (the game keeps it as compiled), or None.
pub fn read_only(key: &str) -> Option<&'static str> {
    match key {
        "func" | "ep" | "ccsc" | "ccsc2" | "anm" | "chain" => Some("A part of the game's code: kept as compiled."),
        "msg" => Some("The dialogue table it uses: kept as compiled for now."),
        _ => None,
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn names() {
        assert_eq!(humanize("chatCmdAcceptMessages"), "Chat cmd accept messages");
        assert_eq!(humanize("optionMenuHelp"), "Option menu help");
        assert_eq!(humanize("FIELDINFO2"), "FIELDINFO 2");
        assert_eq!(table_title("itemShopItemList_03"), "Item shop: Lambda Server");
        assert_eq!(table_title("evMsgM101p"), "Main story event 101 (Parody Mode)");
        assert_eq!(table_title("word_b2"), "Gate words, second column: Theta Server");
        assert_eq!(table_title("enemyList23"), "Enemies: Lambda Server, level band 3");
    }
}
