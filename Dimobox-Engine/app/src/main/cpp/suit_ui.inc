static const char* suitName(int index,bool en){
    static constexpr const char* names[][2]={
        {"Направление урона","Damage direction"},{"Радар врагов","Enemy radar"},{"Радар опыта","XP radar"},
        {"Режим G.O.D.","G.O.D. mode"},{"Защита G.O.D.","G.O.D. resistance"},{"Время G.O.D.","G.O.D. duration"},
        {"Запас здоровья","Health capacity"},{"Эффект аптечек","Health pickups"},{"Сопротивление урону","Damage resistance"},
        {"Запас энергии","Energy capacity"},{"Энергия из предметов","Energy pickups"},{"Регенерация энергии","Energy recharge"},
        {"Ёмкость щита","Shield capacity"},{"Скорость зарядки щита","Shield recharge"},{"Задержка зарядки щита","Shield delay"}
    };
    return names[index][en];
}
static const char* terminalPage(int page,bool en){
    static constexpr const char* names[][2]={{"Оружие и броня","Weapons and armor"},{"HUD и радар","HUD and radar"},
        {"Режим G.O.D.","G.O.D. mode"},{"Здоровье","Health"},{"Энергия","Energy"},{"Щит","Shield"}};
    return names[page][en];
}
static void changeTerminalPage(App& a,int dir){
    a.suitPage=(a.suitPage+dir+6)%6;
    a.upgradeSel=0;a.upgradeNoticeUntil=0;
    a.game.terminalCue(Game::TerminalCue::Hover);
}
static std::string suitState(const Game& g,int n,bool en){
    if(g.installed(n))return en?"Installed":"Установлено";
    if(!g.installed(Game::prerequisite(n)))return std::string(en?"Requires  ":"Нужно  ")+suitName(Game::prerequisite(n),en);
    return "100 XP";
}
