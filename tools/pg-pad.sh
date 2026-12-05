# tools/pg-pad.sh - game controller helpers for tools/pg (sourced, not run). POSIX sh, no dependencies beyond what Raspberry Pi OS
# ships; every missing tool is reported, never fatal. Uses die/warn/PG_HOME/BUILD from tools/pg.
#
#   pad_pair ps5|xbox     the menu's GAMEPAD screen: find, pair, trust and connect a Bluetooth controller; says which step failed
#   bt_reconnect_bg       reconnect every paired gaming device in the background (menu start, game start)
#   gamepad_doctor        `pg gamepad-doctor`: a checklist of everything a controller needs, for SSH

PAD_RE='controller|dualsense|dualshock|xbox|gamepad|joystick|8bitdo|stadia|joy-con|playstation|gamesir|nintendo'
TAB=$(printf '\t')
ESC=$(printf '\033')

have() { command -v "$1" >/dev/null 2>&1; }
with_timeout() { _n=$1; shift; if have timeout; then timeout "$_n" "$@"; else "$@"; fi; }
# passwordless sudo when there is one, else the plain command (works for root and for commands that need no rights)
as_root() { if [ "$(id -u 2>/dev/null)" = 0 ]; then "$@"; elif have sudo && sudo -n true 2>/dev/null; then sudo -n "$@"; else "$@"; fi; }
bt_clean() { tr -d '\r' | sed "s/$ESC\\[[0-9;?]*[A-Za-z]//g"; }

# ------------------------------------------------------------------------------------------ bluetoothctl helpers
# One bluetoothctl process fed through stdin: the pairing agent only lives as long as the process, so pair/trust/connect
# must share it. "@sleep N" lines wait (bluetoothctl answers asynchronously). Output is the session transcript.
bt_session() {
    _secs=$1; shift
    {
        for _c in "$@"; do
            case $_c in @sleep*) sleep "${_c#@sleep }";; *) printf '%s\n' "$_c";; esac
        done
        sleep 1
    } | with_timeout "$_secs" bluetoothctl 2>&1 | bt_clean
}

bt_info() { with_timeout 6 bluetoothctl info "$1" 2>/dev/null | bt_clean || true; }

# "MAC<TAB>name" per known device; $1 = paired | all
bt_devices() {
    if [ "${1:-all}" = paired ]; then
        _o=$(with_timeout 6 bluetoothctl devices Paired 2>/dev/null || true)
        case $_o in *Device*) ;; *) _o=$(with_timeout 6 bluetoothctl paired-devices 2>/dev/null || true);; esac
    else
        _o=$(with_timeout 6 bluetoothctl devices 2>/dev/null || true)
    fi
    printf '%s\n' "$_o" | bt_clean | awk '$1 == "Device" && NF >= 2 { m = $2; $1 = ""; $2 = ""; sub(/^ +/, ""); printf "%s\t%s\n", m, $0 }'
}

# Is this device a game controller? Not by name alone: also "Icon: input-gaming" or a HID service that is not a keyboard / mouse.
# $1 = name and `bluetoothctl info` text
bt_is_gaming() {
    printf '%s\n' "$1" | grep -qiE "(^|[^a-z])($PAD_RE|wireless controller|pro controller)" && return 0
    printf '%s\n' "$1" | grep -qiE 'Icon:[[:space:]]*input-gaming' && return 0
    if printf '%s\n' "$1" | grep -qiE 'UUID:.*(00001124-|00001812-)'; then
        printf '%s\n' "$1" | grep -qiE 'Icon:[[:space:]]*(input-keyboard|input-mouse|input-tablet|audio|phone|computer)' && return 1
        return 0
    fi
    return 1
}

# "MAC<TAB>name<TAB>flags" per gaming device (flags: p paired, c connected, r seen in the last scan); $1 = paired | all
bt_gaming_list() {
    bt_devices "$1" | while IFS=$TAB read -r _mac _name; do
        [ -n "$_mac" ] || continue
        _info=$(bt_info "$_mac")
        bt_is_gaming "$_name
$_info" || continue
        _fl=""
        case $_info in *"Paired: yes"*) _fl="${_fl}p";; esac
        case $_info in *"Connected: yes"*) _fl="${_fl}c";; esac
        case $_info in *RSSI:*) _fl="${_fl}r";; esac
        printf '%s\t%s\t%s\n' "$_mac" "$_name" "$_fl"
    done
}

# "eventN<TAB>name<TAB>yes|no" (readable by this user) per input node that looks like a gamepad. The name is all a shell can
# cheaply test; the games look at the capability bits themselves.
pad_nodes() {
    for _d in "${PG_SYSFS_ROOT:-/sys}"/class/input/event*; do
        [ -e "$_d" ] || continue
        _n=$(cat "$_d/device/name" 2>/dev/null || echo '?')
        case $_n in *[Mm]otion*|*[Tt]ouchpad*|*[Aa]ccelerometer*) continue;; esac
        if printf '%s\n' "$_n" | grep -qiE "$PAD_RE"; then
            _e=$(basename "$_d"); _r=no; [ -r "${PG_DEV_ROOT:-/dev}/input/$_e" ] && _r=yes
            printf '%s\t%s\t%s\n' "$_e" "$_n" "$_r"
        fi
    done
}

pad_wait_node() {   # wait up to $1 s for a gamepad input node
    _t=0
    while [ "$_t" -lt "$1" ]; do
        [ -n "$(pad_nodes)" ] && return 0
        sleep 1; _t=$((_t + 1))
    done
    return 1
}

# ------------------------------------------------------------------------------------------ preparing the radio
# Each step prints "== STEP" for the screen and, when it cannot go on, "!! code" (the menu explains the code) and returns 1.
bt_prepare() {
    have bluetoothctl || { echo '!! nobluez'; return 1; }
    echo '== CHECKING BLUETOOTH'
    if have rfkill; then
        case $(rfkill list bluetooth 2>/dev/null) in *"Soft blocked: yes"*) echo "rfkill: soft blocked, unblocking"; as_root rfkill unblock bluetooth 2>&1 || true; sleep 1;; esac
        case $(rfkill list bluetooth 2>/dev/null) in *"Hard blocked: yes"*) echo "rfkill: hard blocked (a switch)"; echo '!! rfkill'; return 1;; esac
    fi
    if have systemctl && ! systemctl is-active --quiet bluetooth 2>/dev/null; then
        echo "bluetooth.service is not running, starting it"
        as_root systemctl start bluetooth 2>&1 || true
        sleep 2
        systemctl is-active --quiet bluetooth 2>/dev/null || { echo '!! nosvc'; return 1; }
    fi
    _t=0; _have=""
    while [ "$_t" -lt 8 ]; do                                                   # the adapter can take a few seconds after the service starts
        case $(with_timeout 5 bluetoothctl list 2>/dev/null) in *Controller*) _have=1; break;; esac
        ls /sys/class/bluetooth/hci* >/dev/null 2>&1 && { _have=1; break; }
        sleep 1; _t=$((_t + 1))
    done
    if [ -z "$_have" ]; then
        echo "no Bluetooth adapter. Zero 2 W: sudo apt install pi-bluetooth, and no dtoverlay=disable-bt in config.txt"
        grep -hs 'disable-bt' /boot/firmware/config.txt /boot/config.txt 2>/dev/null | grep -v '^[[:space:]]*#' | sed 's/^/config.txt: /' || true
        echo '!! noadapter'; return 1
    fi
    _t=0
    while [ "$_t" -lt 3 ]; do
        case $(with_timeout 5 bluetoothctl show 2>/dev/null) in *"Powered: yes"*) return 0;; esac
        echo "adapter is off, powering on"
        with_timeout 8 bluetoothctl power on 2>&1 | bt_clean || true
        sleep 2
        _t=$((_t + 1))
        [ "$_t" = 2 ] && { as_root rfkill unblock all 2>/dev/null || true; as_root systemctl restart bluetooth 2>/dev/null || true; sleep 3; }
    done
    case $(with_timeout 5 bluetoothctl show 2>/dev/null) in *"Powered: yes"*) return 0;; esac
    echo '!! poweroff'; return 1
}

# Xbox pads usually will not connect on Linux while ERTM is on: switch it off for this boot when we may (permanent fix: docs/pi-setup.md)
bt_ertm_off() {
    _f=/sys/module/bluetooth/parameters/disable_ertm
    [ -r "$_f" ] || return 0
    [ "$(cat "$_f" 2>/dev/null)" = N ] || return 0
    echo "ERTM is on: Xbox pads often cannot connect. Turning it off for this boot"
    as_root sh -c "echo 1 > $_f" 2>/dev/null && echo "ERTM off" || echo "could not switch ERTM off (needs root). Permanent fix: docs/pi-setup.md"
}

# ------------------------------------------------------------------------------------------ reconnecting what is already paired
# Connect every paired gaming device that is not connected yet. Prints one line per device. Quiet when nothing is paired.
bt_reconnect() {
    have bluetoothctl || return 0
    bt_gaming_list paired | while IFS=$TAB read -r _mac _name _fl; do
        case $_fl in *c*) echo "$_name: already connected"; continue;; esac
        as_root bluetoothctl trust "$_mac" >/dev/null 2>&1 || bluetoothctl trust "$_mac" >/dev/null 2>&1 || true
        if with_timeout 10 bluetoothctl connect "$_mac" 2>&1 | bt_clean | grep -q 'Connection successful'; then echo "$_name: connected"; else echo "$_name: not reachable (switch it on, or press its PS / Xbox button)"; fi
    done
}
# at menu or game start: never blocks, never prints, can be switched off with PG_NO_BT_RECONNECT=1
bt_reconnect_bg() {
    [ -n "${PG_NO_BT_RECONNECT:-}" ] && return 0
    have bluetoothctl || return 0
    ( bt_reconnect >/dev/null 2>&1 & ) >/dev/null 2>&1 || true
}

# ------------------------------------------------------------------------------------------ pairing
# One attempt: agent + pair + trust + connect in a single bluetoothctl session. Succeeds when the device reports Connected: yes.
bt_pair_attempt() {
    _out=$(bt_session 50 'power on' 'agent NoInputNoOutput' 'default-agent' 'pairable on' "pair $1" '@sleep 9' "trust $1" '@sleep 1' "connect $1" '@sleep 8' "info $1")
    printf '%s\n' "$_out" | grep -E 'Pairing|Failed|Connection|Connected|AlreadyExists|org.bluez|Paired|Trusted' | sed 's/^/  /' || true
    case $_out in *"Connected: yes"*) return 0;; esac
    case $_out in *"Paired: yes"*|*AlreadyExists*) echo 'paired:yes' > "${BT_STATE:-/dev/null}";; esac
    return 1
}

# Find and bring in a controller. Prints "## name X" on success or "!! code" on failure.
bt_pair_flow() {
    _kind=$1
    bt_prepare || return 1
    [ "$_kind" = xbox ] && bt_ertm_off
    echo '== LOOKING FOR PAIRED CONTROLLERS'
    _r=$(bt_reconnect)
    [ -n "$_r" ] && printf '%s\n' "$_r" | sed 's/^/  /'
    _have=$(printf '%s\n' "$_r" | grep -E 'connected$' | head -n 1 | sed 's/: .*//' || true)
    if [ -n "$_have" ]; then
        echo "## name $_have"
        return 0
    fi
    _round=1; _cand=""
    while [ "$_round" -le 3 ] && [ -z "$_cand" ]; do
        echo "== SEARCHING ($_round/3)"
        bt_session 22 'power on' 'agent NoInputNoOutput' 'default-agent' 'pairable on' 'scan on' '@sleep 9' 'scan off' | grep -E '\[NEW\] Device' | sed 's/^/  /' || true
        _cand=$(bt_gaming_list all | sort -t "$TAB" -k3 -r | head -n 4)         # entries seen in this scan first
        _round=$((_round + 1))
    done
    [ -n "$_cand" ] || { echo '!! noscan'; return 1; }
    _last=nopair
    printf '%s\n' "$_cand" | { while IFS=$TAB read -r _mac _name _fl; do
        echo "found $_name ($_mac)"
        case $_name in *[Xx]box*) bt_ertm_off;; esac
        _n=1; _removed=""
        while [ "$_n" -le 3 ]; do
            echo "== PAIRING $_n/3"
            BT_STATE=$(mktemp); export BT_STATE
            if bt_pair_attempt "$_mac"; then
                rm -f "$BT_STATE"
                echo "== WAITING FOR THE INPUT DEVICE"
                if pad_wait_node 10; then
                    echo "## name $_name"
                    pad_nodes | grep -q "${TAB}yes\$" || echo '!! noperm'
                    exit 0
                fi
                echo "connected but no input node appeared"; echo "## name $_name"; echo '!! noinput'; exit 0
            fi
            _p=$(cat "$BT_STATE" 2>/dev/null || true); rm -f "$BT_STATE"
            if [ -n "$_p" ]; then _last=noconnect; else _last=nopair; fi
            if [ -n "$_p" ] && [ -z "$_removed" ] && [ "$_n" -ge 2 ]; then          # paired but will not connect: forget it and pair afresh, once
                echo "removing $_name and pairing again"
                bluetoothctl remove "$_mac" 2>&1 | bt_clean || true
                _removed=1
            fi
            sleep 2; _n=$((_n + 1))
        done
        echo "## last $_last"
    done; } || true
    return 0
}

# What the screen says for a failure code. Sets PAD_MSG (headline lines split by |) and PAD_HINT (smaller lines, split by |).
bt_explain() {
    _name=${2:-}
    case $1 in
    nobluez)   PAD_MSG="BLUETOOTH TOOLS ARE NOT INSTALLED"; PAD_HINT="OVER SSH RUN:|SUDO APT INSTALL BLUEZ";;
    rfkill)    PAD_MSG="BLUETOOTH IS SWITCHED OFF BY A SWITCH"; PAD_HINT="OVER SSH RUN:|SUDO RFKILL UNBLOCK BLUETOOTH|PG GAMEPAD-DOCTOR SHOWS MORE";;
    nosvc)     PAD_MSG="THE BLUETOOTH SERVICE WOULD NOT START"; PAD_HINT="OVER SSH RUN:|SUDO SYSTEMCTL ENABLE --NOW BLUETOOTH|JOURNALCTL -U BLUETOOTH -N 30";;
    noadapter) PAD_MSG="NO BLUETOOTH ADAPTER FOUND"; PAD_HINT="PI ZERO 2 W: SUDO APT INSTALL PI-BLUETOOTH|AND NO DTOVERLAY=DISABLE-BT IN CONFIG.TXT|THEN REBOOT. PG GAMEPAD-DOCTOR SHOWS MORE";;
    poweroff)  PAD_MSG="THE BLUETOOTH ADAPTER WOULD NOT SWITCH ON"; PAD_HINT="OVER SSH RUN:|SUDO RFKILL UNBLOCK ALL|SUDO SYSTEMCTL RESTART BLUETOOTH";;
    noscan)    PAD_MSG="NO CONTROLLER FOUND"; PAD_HINT="PUT IT IN PAIRING MODE AND TRY AGAIN|PS5: HOLD CREATE + PS UNTIL THE LIGHT FLASHES|XBOX: HOLD THE PAIR BUTTON UNTIL THE LOGO FLASHES FAST";;
    nopair)    PAD_MSG="FOUND ${_name:-A CONTROLLER} BUT PAIRING FAILED"; PAD_HINT="SWITCH IT OFF, PUT IT IN PAIRING MODE AND TRY AGAIN|DETAILS: $PG_HOME/BLUETOOTH.LOG";;
    noconnect) PAD_MSG="PAIRED BUT IT WOULD NOT CONNECT"; PAD_HINT="XBOX PADS: SEE ERTM IN DOCS/PI-SETUP.MD|TRY: PG GAMEPAD-DOCTOR|DETAILS: $PG_HOME/BLUETOOTH.LOG";;
    noinput)   PAD_MSG="CONNECTED, BUT NO INPUT DEVICE APPEARED"; PAD_HINT="THE KERNEL DRIVER IS MISSING OR THE PAD IS IN THE WRONG MODE|PG GAMEPAD-DOCTOR SHOWS WHAT THE KERNEL SEES";;
    noperm)    PAD_MSG="CONTROLLER CONNECTED BUT NOT READABLE"; PAD_HINT="ADD THE USER TO THE GROUP INPUT:|SUDO USERMOD -AG INPUT \$USER|THEN LOG IN AGAIN OR REBOOT";;
    *)         PAD_MSG="NO CONTROLLER CONNECTED"; PAD_HINT="PUT IT IN PAIRING MODE AND TRY AGAIN|DETAILS: $PG_HOME/BLUETOOTH.LOG";;
    esac
}

# the result screen: headline, hints, and below it the live state of the controller as the SDK sees it (name, USB / Bluetooth, battery)
pad_result() {   # state(ok|fail) msg hint kind
    PG_MENU_MODE=padresult PG_MENU_STATE="$1" PG_MENU_MSG="$2" PG_MENU_HINT="$3" PG_MENU_ART="${4:-}" "$BUILD/apps/menu/menu" --frames 1500 >/dev/null 2>&1 || true
}

pad_pair() {
    kind=$1
    if [ "$kind" = ps5 ]; then how="PS5: HOLD CREATE + PS UNTIL THE LIGHT FLASHES"; else how="XBOX: HOLD THE PAIR BUTTON UNTIL THE LOGO FLASHES FAST"; fi
    log=$PG_HOME/bluetooth.log; mkdir -p "$PG_HOME"; : > "$log"
    PG_GATE=0 PG_MENU_MODE=msg PG_MENU_ART="$kind" PG_MENU_LOG="$log" PG_MENU_MSG="$how" "$BUILD/apps/menu/menu" >/dev/null 2>&1 &
    mpid=$!
    bt_pair_flow "$kind" >>"$log" 2>&1 || true
    echo "== DONE" >>"$log"
    kill "$mpid" 2>/dev/null || true; wait "$mpid" 2>/dev/null || true
    code=$(sed -n 's/^!! //p' "$log" | tail -n 1)
    name=$(sed -n 's/^## name //p' "$log" | tail -n 1)
    last=$(sed -n 's/^## last //p' "$log" | tail -n 1)
    if [ -z "$code" ] && [ -n "$name" ]; then
        pad_result ok "${name}|CONNECTED" "START + SHARE FOR 2 SECONDS LEAVES A GAME|IT RECONNECTS BY ITSELF: PRESS ITS PS / XBOX BUTTON" "$kind"
    else
        [ -n "$code" ] || code=${last:-none}
        bt_explain "$code" "$name"
        if [ -n "$name" ] && { [ "$code" = noinput ] || [ "$code" = noperm ]; }; then PAD_MSG="$name|$PAD_MSG"; fi
        pad_result fail "$PAD_MSG" "$PAD_HINT" "$kind"
    fi
}

# ------------------------------------------------------------------------------------------ the doctor
# A plain checklist for SSH: [ OK ] / [FAIL] / [ -- ] (information) per item, with the fix next to every FAIL. Always exits 0.
d_ok()   { printf '[ OK ] %s\n' "$*"; }
d_fail() { printf '[FAIL] %s\n' "$*"; D_FAILS=$((D_FAILS + 1)); }
d_info() { printf '[ -- ] %s\n' "$*"; }
d_fix()  { printf '       fix: %s\n' "$*"; }

conf_has() {   # conf_has FILE KEY VALUE: an uncommented "KEY = VALUE" line exists
    [ -r "$1" ] && grep -E "^[[:space:]]*$2[[:space:]]*=[[:space:]]*$3[[:space:]]*(#.*)?$" "$1" >/dev/null 2>&1
}

gamepad_doctor() {
    D_FAILS=0
    echo "pg gamepad-doctor: what a game controller needs on this Pi (USB needs only the last block)"
    echo
    echo "-- Bluetooth"
    if have bluetoothctl; then d_ok "bluetoothctl is installed ($(bluetoothctl --version 2>/dev/null || echo '?'))"
    else d_fail "bluetoothctl is not installed (no BlueZ)"; d_fix "sudo apt install bluez"; fi
    if have systemctl; then
        if systemctl is-active --quiet bluetooth 2>/dev/null; then d_ok "bluetooth.service is running"
        else d_fail "bluetooth.service is not running"; d_fix "sudo systemctl enable --now bluetooth"; fi
        if systemctl is-enabled --quiet bluetooth 2>/dev/null; then d_ok "bluetooth.service starts at boot"
        else d_info "bluetooth.service is not enabled at boot"; d_fix "sudo systemctl enable bluetooth"; fi
    else d_info "systemctl not found: cannot check bluetooth.service"; fi
    if have rfkill; then
        _rf=$(rfkill list bluetooth 2>/dev/null || true)
        case $_rf in
            "") d_fail "rfkill lists no Bluetooth device (no adapter)";;
            *"Hard blocked: yes"*) d_fail "Bluetooth is hard blocked (a switch or the hardware)"; d_fix "check any wireless switch; sudo rfkill list";;
            *"Soft blocked: yes"*) d_fail "Bluetooth is soft blocked"; d_fix "sudo rfkill unblock bluetooth";;
            *) d_ok "rfkill: Bluetooth is not blocked";;
        esac
    else d_info "rfkill not found"; fi
    _cfg=/boot/firmware/config.txt; [ -r "$_cfg" ] || _cfg=/boot/config.txt
    if [ -r "$_cfg" ] && grep -E '^[[:space:]]*dtoverlay=(disable-bt|pi3-disable-bt)' "$_cfg" >/dev/null 2>&1; then
        d_fail "$_cfg disables Bluetooth (dtoverlay=disable-bt)"; d_fix "remove that line, then sudo reboot"
    else d_ok "config.txt does not disable Bluetooth"; fi
    if have dpkg; then
        if dpkg -s pi-bluetooth >/dev/null 2>&1; then d_ok "package pi-bluetooth is installed (loads the Zero 2 W Bluetooth firmware)"
        elif grep -qi 'raspberry pi' /proc/device-tree/model 2>/dev/null; then d_fail "package pi-bluetooth is not installed"; d_fix "sudo apt install pi-bluetooth bluez-firmware, then sudo reboot"
        else d_info "pi-bluetooth: not a Raspberry Pi, not needed"; fi
    fi
    if ls /sys/class/bluetooth/hci* >/dev/null 2>&1; then d_ok "an adapter exists: $(ls /sys/class/bluetooth 2>/dev/null | tr '\n' ' ')"
    else d_fail "no Bluetooth adapter in /sys/class/bluetooth"; d_fix "Zero 2 W: pi-bluetooth + no disable-bt; else a USB dongle"; fi
    if have bluetoothctl; then
        _show=$(with_timeout 5 bluetoothctl show 2>/dev/null | bt_clean || true)
        case $_show in
            "") d_fail "bluetoothctl show: no default adapter or bluetoothd does not answer"; d_fix "sudo systemctl restart bluetooth; bluetoothctl list";;
            *"Powered: yes"*) d_ok "adapter is powered on";;
            *) d_fail "adapter is powered off"; d_fix "bluetoothctl power on";;
        esac
        case $_show in *"Pairable: yes"*) d_ok "adapter is pairable";; "") ;; *) d_info "adapter is not pairable right now (the GAMEPAD screen turns it on)";; esac
    fi
    _main=/etc/bluetooth/main.conf; _inp=/etc/bluetooth/input.conf
    if [ -r "$_main" ]; then
        if conf_has "$_main" FastConnectable '[Tt]rue'; then d_ok "main.conf: FastConnectable = true"
        else d_info "main.conf: FastConnectable is not true (helps pads reconnect fast)"; d_fix "set FastConnectable = true in [General] of $_main, sudo systemctl restart bluetooth"; fi
        if conf_has "$_main" AutoEnable '[Tt]rue'; then d_ok "main.conf: AutoEnable = true"
        else d_info "main.conf: AutoEnable is not true (adapter may stay off after boot)"; d_fix "set AutoEnable=true in [Policy] of $_main"; fi
    else d_info "$_main not readable"; fi
    if [ -r "$_inp" ]; then
        if conf_has "$_inp" ClassicBondedOnly '[Ff]alse'; then d_ok "input.conf: ClassicBondedOnly = false"
        else d_info "input.conf: ClassicBondedOnly is not false (some pads cannot reconnect on recent BlueZ)"; d_fix "set ClassicBondedOnly=false in [General] of $_inp, sudo systemctl restart bluetooth"; fi
    else d_info "$_inp not readable or missing (defaults apply)"; fi
    _er=/sys/module/bluetooth/parameters/disable_ertm
    if [ -r "$_er" ]; then
        case $(cat "$_er" 2>/dev/null) in
            Y|1) d_ok "ERTM is disabled (good for Xbox pads)";;
            *) d_info "ERTM is on: Xbox Wireless Controllers often cannot connect"; d_fix "echo 'options bluetooth disable_ertm=1' | sudo tee /etc/modprobe.d/bluetooth.conf, then reboot";;
        esac
    else d_info "no disable_ertm parameter (bluetooth module not loaded or built in)"; fi
    echo
    echo "-- Paired and connected controllers"
    if have bluetoothctl; then
        _any=""
        for _scope in paired all; do
            bt_gaming_list "$_scope" > "${TMPDIR:-/tmp}/pg-doctor.$$" 2>/dev/null || true
            while IFS=$TAB read -r _mac _name _fl; do
                [ -n "$_mac" ] || continue
                _any=1
                case $_fl in *p*) _pp="paired";; *) _pp="not paired";; esac
                case $_fl in *c*) _cc="CONNECTED";; *) _cc="not connected";; esac
                _bat=$(bt_info "$_mac" | sed -n 's/.*Battery Percentage:.*(\([0-9]*\)).*/\1%/p' | head -n 1)
                _tr=$(bt_info "$_mac" | grep -c 'Trusted: yes' || true)
                if [ "$_scope" = paired ] || [ "$_pp" = "not paired" ]; then
                    printf '[ -- ] %s %s: %s, %s, %s%s\n' "$_mac" "$_name" "$_pp" "$([ "$_tr" = 1 ] && echo trusted || echo 'NOT trusted')" "$_cc" "${_bat:+, battery $_bat}"
                    case $_fl in *p*) case $_fl in *c*) ;; *) d_fix "pg gamepad (GAMEPAD in the menu) reconnects it; press its PS / Xbox button";; esac;; esac
                fi
            done < "${TMPDIR:-/tmp}/pg-doctor.$$"
            rm -f "${TMPDIR:-/tmp}/pg-doctor.$$"
            [ "$_scope" = paired ] && [ -n "$_any" ] && break
        done
        [ -n "$_any" ] || d_info "no gaming device is paired or was seen (hold the pairing buttons and run: pg gamepad)"
    else d_info "skipped: no bluetoothctl"; fi
    echo
    echo "-- The kernel and this user (also needed for USB pads)"
    if [ "$(id -u 2>/dev/null)" = 0 ]; then d_ok "running as root: /dev/input is readable"
    elif id -nG 2>/dev/null | tr ' ' '\n' | grep -qx input; then d_ok "user $(id -un) is in the group input"
    else d_fail "user $(id -un) is not in the group input: /dev/input is not readable"; d_fix "sudo usermod -aG input $(id -un), then log in again (or reboot)"; fi
    if [ -d "${PG_SYSFS_ROOT:-/sys}/class/input" ]; then
        _nodes=$(pad_nodes)
        if [ -n "$_nodes" ]; then
            printf '%s\n' "$_nodes" | while IFS=$TAB read -r _e _n _r; do
                if [ "$_r" = yes ]; then d_ok "/dev/input/$_e '$_n' looks like a gamepad and is readable"
                else d_fail "/dev/input/$_e '$_n' looks like a gamepad but is NOT readable by $(id -un)"; d_fix "sudo usermod -aG input $(id -un), then log in again"; fi
            done
            D_FAILS=$((D_FAILS + $(printf '%s\n' "$_nodes" | grep -c "${TAB}no\$" || true)))
        else d_info "no input node looks like a gamepad (USB: plug it in; Bluetooth: connect it first)"; fi
        _js=$(ls /dev/input/js* 2>/dev/null | tr '\n' ' ' || true)
        [ -n "$_js" ] && d_info "legacy joystick nodes: $_js" || true
    else d_info "/sys/class/input not found (not Linux?)"; fi
    _bats=""
    for _b in "${PG_SYSFS_ROOT:-/sys}"/class/power_supply/*; do
        [ -e "$_b/scope" ] && [ "$(cat "$_b/scope" 2>/dev/null)" = Device ] || continue
        _bn=$(basename "$_b"); _mn=$(cat "$_b/model_name" 2>/dev/null || true)
        printf '%s %s\n' "$_bn" "$_mn" | grep -qiE "$PAD_RE|battery" || continue
        _bats=1
        d_info "battery $_bn ${_mn:+($_mn) }$(cat "$_b/capacity" 2>/dev/null || echo '?')% $(cat "$_b/status" 2>/dev/null || true)"
    done
    [ -n "$_bats" ] || d_info "no controller battery in /sys/class/power_supply (normal for USB-only or non-reporting pads)"
    if [ "${1:-}" = --sdl ] && [ -x "$BUILD/apps/menu/menu" ]; then
        echo
        echo "-- What SDL (the games) sees"
        "$BUILD/apps/menu/menu" --info 2>&1 | grep -iE 'joystick|controller' | sed 's/^/       /' || true
    else d_info "add --sdl to also list what SDL sees (needs the menu built; stop the menu first if it runs)"; fi
    echo
    if [ "$D_FAILS" -eq 0 ]; then echo "doctor: nothing failed. If a pad still is not recognised: pg gamepad, and read $PG_HOME/bluetooth.log"
    else echo "doctor: $D_FAILS item(s) FAILED: fix them top to bottom, then run pg gamepad again. Full guide: docs/pi-setup.md section 7"; fi
    return 0
}
