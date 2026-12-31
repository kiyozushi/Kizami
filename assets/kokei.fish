# Kizami 011e. Loaded only for integrated Fish panes.
set -g fish_greeting

function __kizami_roll
    set -l roll (command python3 "$KOKEI_ROOT/rolls.py" env 2>/dev/null)
    test (count $roll) -eq 5; or return 1
    set -gx KOKEI_FRAME $roll[1]
    set -gx KOKEI_STOCK $roll[2]
    set -gx KOKEI_ACCENT $roll[3]
    set -gx KOKEI_INK $roll[4]
    set -gx KOKEI_BASE $roll[5]
end

function fish_prompt
    set -l rc $status
    set -l ink (printf '\e[94m')
    set -l plain (set_color normal)
    set -l cols (math "max(1,$COLUMNS - 1)")
    set -l clock (date '+%H:%M')
    set -l stamp (printf '%02d %s │  %s' "$KOKEI_FRAME" "$KOKEI_STOCK" "$clock")
    set -l path (string replace -ra '[[:cntrl:]]' '?' -- (prompt_pwd))
    set -l name " $USER@$hostname │ "
    set -l branch ''
    if test $cols -ge 72; and type -q git
        set -l ref (command git symbolic-ref -q --short HEAD 2>/dev/null)
        if test -n "$ref"
            set branch "   "(string shorten -m 22 -- "$ref")
        end
    end
    if test $cols -lt 64
        set name ''
    end
    if test $cols -lt 44
        set stamp "$clock"
    end
    set -l prefix '╭─● '
    set -l left "$prefix$name $path$branch"
    if test (string length -V -- "$left ●──● $stamp") -gt $cols
        set branch ''
        set left "$prefix$name $path"
    end
    if test (string length -V -- "$left ●──● $stamp") -gt $cols
        set -l room (math "$cols - "(string length -V -- "$prefix$name  ●──● $stamp"))
        if test $room -lt 12
            set name ''
            set room (math "$cols - "(string length -V -- "$prefix  ●──● $stamp"))
        end
        if test $room -gt 2
            set path (string shorten -l -m $room -- "$path")
        end
        set left "$prefix$name $path"
    end
    set -l gap (math "$cols - "(string length -V -- "$left ●● $stamp"))
    if test $gap -ge 2
        printf '%s%s%s%s %s%s%s ●%s● %s%s\n' "$ink" "$prefix" "$name" "$plain" "$path" "$ink" "$branch" (string repeat -n $gap '─') "$plain" "$stamp"
    else
        printf '%s%s%s\n' "$ink" (string shorten -l -m $cols -- "$left") "$plain"
    end
    printf '%s╰─%s' "$ink" "$plain"
    if test $rc -ne 0
        printf '%s✗ %d%s ' (set_color red) $rc "$plain"
    end
    printf '%s❯ %s' "$ink" "$plain"
end

# Solid spans prevent interior seams. Half cells smooth the outer diagonals.
function __kizami_frame
    set -l upper '▀'
    set -l lower '▄'
    if test "$KIZAMI_SOLID_CAPS" = 1
        set upper (printf '\uF8E0')
        set lower (printf '\uF8E1')
    end
    set -l row $argv[1]
    set -l height $argv[2]
    set -l start (math "floor(($height - 6) / 2) + 1")
    set -l index (math "$row - $start + 1")
    printf '\e[94m'
    if test $row -eq 1
        printf '┏━━━━━━━━━━━━━━┓'
    else if test $row -eq $height
        printf '┗━━━━━━━━━━━━━━┛'
    else
        printf '┃'
        switch $index
            case 1
                printf '  \e[104m  \e[49m    %s\e[104m   \e[49m  ' "$lower"
            case 2
                printf '  \e[104m  \e[49m  %s\e[104m  \e[49m%s    ' "$lower" "$upper"
            case 3
                printf '  \e[104m  \e[49m%s\e[104m  \e[49m%s      ' "$lower" "$upper"
            case 4
                printf '  \e[104m  \e[49m%s\e[104m  \e[49m%s      ' "$upper" "$lower"
            case 5
                printf '  \e[104m  \e[49m  %s\e[104m  \e[49m%s    ' "$upper" "$lower"
            case 6
                printf '  \e[104m  \e[49m    %s\e[104m   \e[49m  ' "$upper"
            case '*'
                printf '              '
        end
        printf '┃'
    end
    printf '\e[0m   '
end

function kokei_fetch
    type -q fastfetch; or return 0
    set -l cfg "$KOKEI_ROOT/terminal/fetch.jsonc"
    test -r "$cfg"; or return 0
    set -l opts --logo none --pipe false --color-keys 94
    set -l info
    if set -q KIZAMI_FETCH; and test -r "$KIZAMI_FETCH"
        set info (command fastfetch --config "$KIZAMI_FETCH" $opts 2>/dev/null)
        or set info
    end
    if test (count $info) -eq 0
        set info (command fastfetch --config "$cfg" $opts 2>/dev/null)
        or return 0
    end
    while test (count $info) -gt 0; and not string match -qr '\S' -- "$info[-1]"
        set -e info[-1]
    end
    set -l n (count $info)
    test $n -gt 0; or return 0
    set -l height (math "max(8,$n)")
    set -l framed 1
    for line in $info
        if test (string length -V -- "$line") -ge (math "$COLUMNS - 19")
            set framed 0
        end
    end
    printf '\n\e[94m K A I R O   /   K Ō K E I     ·    A L P H A  0 1\e[0m\n\n'
    if test $framed -eq 0
        printf '%s\n' $info
    else
        for i in (seq $height)
            __kizami_frame $i $height
            if test $i -le $n
                printf '%s' "$info[$i]"
            end
            printf '\e[0m\n'
        end
    end
    printf '\n'
end

function __kizami_resize --on-variable COLUMNS
    commandline -f repaint
end

function __kizami_live --on-signal USR1
    __kizami_roll
    commandline -f repaint
end

if not __kizami_roll
    set -gx KOKEI_FRAME 1
    set -gx KOKEI_STOCK Kizami
end
if test "$COLUMNS" -ge 55; and test "$LINES" -ge 16
    kokei_fetch
end
