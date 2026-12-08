# res-picker.sh - the "PICTURE SIZE" screen shared by the outside games' launchers. POSIX sh; source it.
#
#   pg_pick_res DIR     DIR holds the game's `resolution` file ("MODE [nearest]", absent = native).
#                       Started from the menu ($PG_MENU_BIN set): shows the picker with the saved mode highlighted,
#                       saves the choice, and returns 1 when BACK was chosen (the launcher then exits without playing).
#                       Either way it sets:
#                         PG_RES     "" for the screen's own size, else lines ("240", "540") or an exact size ("320x240")
#                         PG_FILTER  "nearest" or ""
#   pg_set_res DIR MODE [nearest|smooth]    the same choice from the command line (`run.sh --res ...`)
#
# What a mode means (the game's build has to honour it; see extras/README.md, "Render size"):
#   a number of lines  widescreen, as wide as the screen's shape needs, scaled up to fill the screen
#   WxH                exactly that size; a 4:3 size keeps its shape, with black bars at the sides
PG_RES_CHOICES="native|FULL|SCREEN SIZE;720|WIDE 720|1280 X 720;540|WIDE 540|960 X 540;480|WIDE 480|853 X 480;360|WIDE 360|640 X 360;240|WIDE 240|427 X 240;640x480|640 X 480|4:3 WITH BARS;320x240|320 X 240|4:3 LIKE THE N64"

pg_read_res() {
    PG_RES=; PG_FILTER=
    if [ -s "$1/resolution" ]; then
        read -r _m _f < "$1/resolution" || true
        case ${_m:-} in [1-9]*) PG_RES=$_m;; esac
        [ "${_f:-}" = nearest ] && PG_FILTER=nearest
    fi
    return 0
}

pg_write_res() {   # DIR MODE FILTER
    if [ "$2" = native ] && [ -z "$3" ]; then rm -f "$1/resolution"; else mkdir -p "$1" && echo "$2 $3" > "$1/resolution"; fi
}

pg_pick_res() {
    pg_read_res "$1"
    [ -n "${PG_MENU_BIN:-}" ] && [ -x "$PG_MENU_BIN" ] || return 0
    _sw=0; [ -n "$PG_FILTER" ] && _sw=1
    _pick=$(PG_MENU_MODE=choose PG_MENU_TITLE="PICTURE SIZE" PG_MENU_CURRENT="${PG_RES:-native}" PG_MENU_SWITCH="SMOOTH|SHARP PIXELS" PG_MENU_SWITCH_ON=$_sw \
        PG_MENU_CHOICES="$PG_RES_CHOICES" "$PG_MENU_BIN" 2>/dev/null) || _pick=
    [ -n "$_pick" ] || return 1
    _tab=$(printf '\t')
    _mode=${_pick%%"$_tab"*}
    case $_pick in *"${_tab}1") _f=nearest;; *) _f=;; esac
    pg_write_res "$1" "$_mode" "$_f"
    pg_read_res "$1"
}

pg_set_res() {     # DIR [MODE [FILTER]]
    if [ $# -lt 2 ]; then
        if [ -s "$1/resolution" ]; then cat "$1/resolution"; else echo native; fi
        return 0
    fi
    case $2 in
        native|[1-9]*x[1-9]*|[1-9]*) ;;
        *) echo "use native, a number of lines (240 360 480 540 720) or a size (320x240 640x480)" >&2; return 1;;
    esac
    case ${3:-} in ""|smooth) _f=;; nearest) _f=nearest;; *) echo "the second word can only be nearest or smooth" >&2; return 1;; esac
    pg_write_res "$1" "$2" "$_f" && echo "render size: $2 $_f"
}
