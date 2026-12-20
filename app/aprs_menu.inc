// Local APRS settings, using the same draft and keypad as the message editor.
const char *const aprsLabels[APSET_ITEMS]={
    "CALL-SSID","FREQ x10 Hz","SYMBOL","STATUS","PATH","BEACON","POSITION","TXDELAY"
};
static unsigned choice;
static const uint8_t limits[APSET_ITEMS]={9,8,2,24,0,0,18,0};
static void formatChoice(void)
{
    if (panel.item==APSET_PATH)
        strcpy(panel.field,choice==2?"WIDE1-1,WIDE2-1":choice?"WIDE1-1":"DIRECT");
    else if (panel.item==APSET_DELAY) sprintf(panel.field,"%u ms",choice*10);
    else if (choice) sprintf(panel.field,"%u min",minutes[choice]);
    else strcpy(panel.field,"OFF");
}

static void showSetting(void)
{
    panel.notice=NULL;
    tap=0;
    switch (panel.item) {
    case APSET_ID: strcpy(panel.field,aprsCall); return;
    case APSET_FREQ10: sprintf(panel.field,"%u",(unsigned)cfg.frequency); return;
    case APSET_STATUS_TEXT: case APSET_SYMBOL: case APSET_POSITION: {
        const char *src=panel.item==APSET_SYMBOL ? cfg.symbol :
            panel.item==APSET_POSITION ? cfg.position : cfg.status;
        unsigned n=limits[panel.item];
        memcpy(panel.field,src,n);
        panel.field[n]=0;
        return;
    }
    case APSET_PATH: choice=cfg.route; break;
    case APSET_PERIOD:
        choice=0;
        while (choice+1<sizeof minutes && minutes[choice]*60u!=cfg.beaconSeconds) choice++;
        break;
    default: choice=cfg.delay10;
    }
    formatChoice();
}

static bool commit(void)
{
    char *s=panel.field;
    unsigned n=strlen(s);
    switch (panel.item) {
    case APSET_ID: {
        if (*s && !validCall(s)) return false;
        char *d=strchr(s,'-');
        cfg.ssid=0;
        if (d) {
            *d++=0;
            cfg.ssid=StrToUL(d);
        }
        memset(cfg.call,0,6);
        memcpy(cfg.call,s,strlen(s));
        break;
    }
    case APSET_FREQ10: {
        if (n!=8) return false;
        uint32_t f=StrToUL(s); // eight decimal digits, any premature end is below 144 MHz
        if (f<14401250 || f>14598750) return false;
        cfg.frequency=aprsFrequency=f;
        startRx();
        RADIO_SetupRegisters(true);
        gUpdateStatus=true;
        break;
    }
    case APSET_SYMBOL:
        if (n!=2 || (s[0]!='/' && s[0]!='\\') || s[1]<'!' || s[1]>'~') return false;
        memcpy(cfg.symbol,s,2); break;
    case APSET_STATUS_TEXT:
        memset(cfg.status,0,24); memcpy(cfg.status,s,n); break;
    case APSET_PATH: cfg.route=choice; break;
    case APSET_PERIOD: cfg.beaconSeconds=minutes[choice]*60; break;
    case APSET_POSITION:
        if (n && (n!=18 || !positionOK(s))) return false;
        memset(cfg.position,0,18); memcpy(cfg.position,s,n); break;
    case APSET_DELAY: cfg.delay10=choice; break;
    }
    // Never retry a pending message with a different address or on a new channel.
    cancelQueue();
    fresh=true;
    saveConfig();
    return true;
}

static void menuKey(KEY_Code_t key)
{
    int dir=key==KEY_UP?-1:1;
    panel.notice=NULL;
    if (panel.page==TX_MENU) {
        if (key==KEY_EXIT) panel.page=TX_LIST;
        if (key==KEY_MENU) panel.page=TX_EDIT;
        if (key==KEY_UP || key==KEY_DOWN)
            panel.item=NUMBER_AddWithWraparound(panel.item,dir,0,APSET_ITEMS-1);
        showSetting();
    } else if (key==KEY_EXIT || key==KEY_MENU) {
        if (key==KEY_MENU && !commit()) { panel.notice="INVALID"; return; }
        panel.page=TX_MENU;
        showSetting();
    } else if (panel.item==APSET_PERIOD || panel.item==APSET_PATH || panel.item==APSET_DELAY) {
        if (key!=KEY_UP && key!=KEY_DOWN) return;
        if (panel.item==APSET_DELAY) choice=NUMBER_AddWithWraparound(choice,dir*10,10,100);
        else choice=NUMBER_AddWithWraparound(choice,dir,0,panel.item==APSET_PATH?2:5);
        formatChoice();
    } else {
        unsigned n=strlen(panel.field);
        if (panel.item==APSET_FREQ10 && key<=KEY_9) {
            if (n<8) { panel.field[n]='0'+key; panel.field[n+1]=0; }
        } else if (panel.item==APSET_SYMBOL && n && (key==KEY_UP || key==KEY_DOWN)) {
            char *c=panel.field+n-1;
            *c=NUMBER_AddWithWraparound(*c,dir,'!','~');
            tap=0;
        } else input(key,limits[panel.item]);
    }
}
