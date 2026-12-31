/* Each row is a key and an action. '|' starts another row.
   The page and the edit transaction continue to belong to the caller. */
#define NAV "Dial Select|MENU Open|EXIT Back"
#define ADJ "Dial Select|MENU Edit / run|*/# Change|EXIT Back"
#define SHIFT_ROWS "TOP/S2 Hold + key|+ Dial Zone|+ 1-9 Zone number|+ 0 All channels"
#define ACCEPT "Dial Adjust|*/# Adjust|MENU Apply|EXIT Cancel"
#define HOME_ROWS "Dial Tune / channel|0-9 Enter frequency|MENU Main menu|Hold_MENU Last call|EXIT VFO / channel|* Width / time slot|# Spectrum|Hold_# Lock / unlock|Hold_UP Scan zone (CH)|" SHIFT_ROWS "|+ * FM / DMR|+ # FM test / DEC|+ MENU Call list|Hold_TOP Help"
#define LAB_ROWS "Dial Select tool|MENU Open|1 Zone monitor|2 Time shift|3 Signal inspector|4 Air log|5 Channel finder|6 ARTS history|7 Discovery|8 Spectrum|9 Signal hunter|EXIT Back"
#define WATCH_ROWS "2/8 Hold A / B|6 Next channel|7 Fixed / auto|5 Smart / fast|* Change layout|# Go to last RX|0 Inspector|Dial Recent calls|MENU Stop watch|1/4 Back to map|3/9 Change zone|EXIT Leave"
static const char *guide_topic(void){
    if(locked)return "LOCKED|Hold_# Unlock on home";
    if(replay_left)return "REPLAY|MENU Stop|EXIT Stop";
    if(own_dial)return "MY ID|0-9 Enter ID|DOWN Erase digit|EXIT Erase / cancel|MENU Apply|* Apply";
    if(page==EDIT && e_ask)return "CONFIRM|MENU Yes|EXIT No";
    if(editing){
        if(comp_panel())return "RX COMP|0 Mode, then dial|Dial Change value|*/# Change value|1-4 Select knob|5 FM / DMR|6 FM high pass|7 Graph / meters|MENU Apply|EXIT Undo all|OFF Bypass|ALC Level speech|COMP Compress peaks|IN/OUT Audio levels|GR Gain reduction";
        if(editing==DELETE_WINDOW)return "DELETE|MENU Confirm in 4 s|EXIT Cancel";
        if(editing==TX_WINDOW)return "REPLAY TX|" ACCEPT "|PTT Play selected";
        if(auto_edit)return "AUTO REC|" ACCEPT "|PARROT One TX reply";
        return "ADJUST|" ACCEPT;
    }
    switch(page){
    case HOME:return shift_status?"TIME SHIFT|1 Play 1x / 2x|EXIT Go live|Shortcut Pause / resume|" HOME_ROWS:"RECEIVE|" HOME_ROWS;
    case ENTRY:return entry_for?"FREQUENCY|0-9 Enter digits|DOWN Erase digit|MENU Accept|EXIT Clear / back":"VFO ENTRY|0-9 Enter digits|DOWN Erase digit|* Step|# Mode|MENU Accept|EXIT Clear / back";
    case MENU:return "MENU|Dial Select|MENU Open|1-9 Open tile|*/# Other page|0 Zone monitor|EXIT Home";
    case ZONES:return "ZONES|Dial Select|MENU Use zone|# Mark / unmark|* Scan zone|EXIT Back";
    case LIST:return "CHANNELS|" NAV "|# Edit channel";
    case SCANSET:return "SCAN SETUP|" ADJ "|SMART All / marked";
    case SCAN:return scan_found?"FOUND SCAN|Dial Next / prev|# Skip held hit|MENU Stay|EXIT Stop":"SCAN|Dial Next / prev|0 Skip until stop|# Block held|MENU Stay|EXIT Stop|" SHIFT_ROWS;
    case RANGESET:return "RANGE SETUP|" ADJ "|MENU Edit limits";
    case RANGE:return "RANGE|Dial Cursor / skip|* Stop / continue|# Learn noise|# Block held hit|MENU Stay|EXIT Stop";
    case FOUND:return "FOUND|Dial Select|MENU Tune / scan|Hold_UP Scan hits|* Save / edit|# Delete hit|EXIT Back";
    case RADIO:return "RADIO|" ADJ "|0-9 Power code|MENU ID / ARTS|ARTS TX Auto beacons";
    case VALUE:return value_for==2?"HUNTER|1 Audio|* Attenuator|# Reset peak|MENU Back|EXIT Back":"LEVEL|" ACCEPT;
    case SCREEN:return "SCREEN|" ADJ "|0-9 Time HHMM";
    case INFO:return "INFO|0 Zone monitor|1 Radio Lab|MENU Back|EXIT Back";
    case KEYS:return "KEYS|" ADJ "|Hold_TOP Help|TOP+S1 Shortcut|Defaults MENU twice";
    case QUICK:return "QUICK|" ADJ "|TOP/S1/S2 Shortcuts";
    case PLAIN:return "SMS|Dial Read message|MENU Write|EXIT Back";
    case CALLS:return "CALLS|" NAV;
    case CALL:return "CALL|Dial Other call|MENU Tune|EXIT Back";
    case SPECTRUM:return "SPECTRUM|Dial Shift span|UP/DN Seek peak|# Strongest|* Sweep/hold/open|4 Peak hold|5 Span|6 Waterfall speed|7 Threshold|8 View / waterfall|9 Mask / restore|0 Quick hints|MENU Stay|EXIT Restore|1-3 Lab peaks only";
    case EDIT:return "EDIT CHANNEL|" ADJ "|0-9 RX / TX freq";
    case NAME:return "NAME|0-9 Multi-tap|# ABC / abc / 123|* Hyphen|Dial Cursor|EXIT Erase|Hold_EXIT Cancel|MENU Accept";
    case MEMBERS:return "MEMBERS|Dial Zone|MENU Toggle / new|*/# Toggle|EXIT Editor";
    case FMAGC:return "RX AGC|" ADJ "|MENU Mode to panel|0+Dial In panel";
    case WRITE:return wr_dial?"ADDRESS|0-9 Enter ID|# Group / private|Dial Contacts|EXIT Erase / back|MENU Accept|* Accept":"WRITE SMS|0-9 Multi-tap|# Character set|* Enter address|Dial Contact|EXIT Erase / back|MENU Send SMS";
    case TXAUDIO:return "TX AUDIO|" ADJ "|MENU Edit alias";
    case REC:return "RECORD|" ADJ "|MENU Recordings|MENU Replay / hold";
    case CLIPS:return "RECORDINGS|Dial Select|MENU Mic on / off|MENU Open slot|EXIT Stop / back";
    case CLIP:return "CLIP|Dial Select|MENU Play / stop|MENU Name / delete|MENU Protect slot|EXIT Back";
    case RADIO_LAB:
        if(rl.pending)return "PIN FREQUENCY|Dial Log slot|MENU Replace|EXIT Cancel";
        switch(rl.tab){
        case RL_MAP:
            if(duo.state && duo.count>1){
                if(inspector==2)return "RECENT RX|Dial Select|MENU Listen|0 Back to A/B|3/9 Change zone|EXIT Leave";
                if(inspector)return "INSPECTOR|0 Back to A/B|Dial History|2/8 Hold A / B|6 Next channel|7 Fixed / auto|1/4 Back to map|MENU Stop|3/9 Change zone|EXIT Leave";
                return "DUAL WATCH|" WATCH_ROWS;
            }
            if(duo.state)return "AUTO LISTEN|1/4 Back to map|7 Auto off|MENU Stop|3/9 Change zone|EXIT Leave";
            if(rl.mode==1)return "ZONE MONITOR|Dial Channel|0 Listen busiest|1 Listen selected|3/9 Change zone|4 Set A then B|5 Map / waterfall|2 Speed / history|6 Priority|7 Auto listen|8 Statistics|*/# Zoom|MENU Stop|EXIT Leave";
            return rl.mode?"LISTEN|Dial Channel|1 Resume survey|3/9 Change zone|*/# Time window|MENU Stop|EXIT Leave":"ZONE MAP|Dial Channel|MENU Start / pin|1 Listen|3/9 Change zone|*/# Time window|EXIT Leave";
        case RL_LOG:
            if(disc_view)return "DISCOVERY|Dial Browse|0 Start / stop|5 Survey + rec|7 Air log|1 Selected zone|2 Play if stopped|* Edit if stopped|EXIT Stop / back";
            if(air_detail)return "AIR LOG DETAIL|Dial Browse|1 Save if stopped|2 Play if stopped|MENU Pin if stopped|0 Start / stop|5 Record|7 Discovery|EXIT Back";
            return "AIR LOG|Dial Browse|MENU Details|0 Start / stop|5 Survey + rec|2 Play if stopped|7 Discovery|EXIT Stop / back";
        case RL_INSPECT:return "INSPECTOR|EXIT Back";
        case RL_HISTORY:return "ARTS HISTORY|Dial Browse|EXIT Back";
        case RL_FIND:return "FINDER|Dial Rank|*/# Time window|EXIT Back";
        default:return "RADIO LAB|" LAB_ROWS;
        }
    case SAT_RX:
        if(sat_ui.mode==SU_PASS)return "SAT PASS|Dial Pass|MENU Track RX|* Current pass|# Set UTC|0 Change view|1/2/5 Alert minutes|8 Record|EXIT Leave";
        if(sat_ui.mode==SU_DATE)return "SAT UTC|Dial Day|0-9 HHMMSS UTC|* Erase digit|MENU Apply|EXIT Leave";
        if(sat_ui.mode==SU_SITE)return "SAT SITE|MENU Passes|# Set UTC|EXIT Leave";
        return sat_ui.mode==SU_EXPIRED?"SAT EXPIRED|# Set UTC|EXIT Leave":"SAT RX|EXIT Back";
    }
    return "HELP|EXIT Back";
}
static u8 guide_index,guide_pages,guide_exit;
static void guide_step(int delta){
    wake();urgent_draw=dirty=1;
    if(delta)guide_index=(guide_index+(delta>0?1:guide_pages-1))%guide_pages;
}
static void guide_open(void){
    guide_text=guide_topic();
    unsigned n=0;
    for(const char *p=guide_text;*p;p++)n+=*p=='|';
    guide_index=0;
    guide_pages=(n+6)/7;
    if(page==HOME && !locked && !replay_left && !editing)guide_pages++;
    guide_step(0);
}
static const char *guide_part(const char *p,char *out,char end){
    int i=0;
    while(*p && *p!=end){if(i<31)out[i++]=*p=='_'?' ':*p;p++;}
    out[i]=0;return *p?p+1:p;
}
static void guide_draw(void){
    static const char *const keys[]={"TOP","TOP+S1","SIDE 1","Hold S1","SIDE 2","Hold S2"};
    char buf[32],k[32],idx[4]={'1'+guide_index,'/','0'+guide_pages,0};
    const char *p=guide_part(guide_text,buf,'|');
    for(int i=0;i<7*guide_index && *p;i++)p=guide_part(p,k,'|');
    int assignments=!*p;
    rect(BOX(0,0,160,128),C_BG);
    rect(BOX(0,0,160,15),C_OFF);
    text(AT(T_,LEFT,3,11,30),"HELP",C_CY);
    text(AT(T_,MID,84,11,101),assignments?"SIDE KEYS":buf,C_FG);
    text(AT(T_,RIGHT,157,11,21),idx,C_CY);
    for(int i=0;i<7;i++){
        const char *key,*action;
        if(assignments){
            key=i<6?keys[i]:"Hold TOP";action=i<6?fn_name[key_fn[i]]:"HELP";
        }else{
            if(!*p)break;
            p=guide_part(p,k,' ');p=guide_part(p,buf,'|');key=k;action=buf;
        }
        int y=16+14*i;
        rect(BOX(2,y,154,13),i&1?C_BG:C_PAN);
        text(AT(T_,LEFT,5,y+10,53),key,C_OR);
        text(AT(T_,LEFT,60,y+10,96),action,C_FG);
    }
    page_scroll(guide_index,1,guide_pages,99);
    rect(BOX(0,115,160,13),C_OFF);
    text(AT(T_,LEFT,4,125,94),guide_pages>1?"Dial / UP DN  Page":"Dial = UP / DN",C_CY);
    text(AT(T_,RIGHT,156,125,62),"EXIT Back",C_GR);
}
