# Ferrix's zsh defaults: history, completion, keys, colours, the prompt, and
# suggestions and highlighting as you type. ~/.zshrc loads this file; put
# your own settings after that line.
[[ -o interactive ]] || return 0

# ---- history ----------------------------------------------------------------
HISTFILE=${HISTFILE:-$HOME/.zsh_history}
HISTSIZE=50000
SAVEHIST=50000
setopt EXTENDED_HISTORY INC_APPEND_HISTORY SHARE_HISTORY HIST_IGNORE_DUPS \
       HIST_IGNORE_SPACE HIST_REDUCE_BLANKS HIST_VERIFY

# ---- comfort ----------------------------------------------------------------
setopt AUTO_CD AUTO_PUSHD PUSHD_IGNORE_DUPS INTERACTIVE_COMMENTS NO_BEEP PROMPT_SUBST
WORDCHARS=${WORDCHARS//[\/=]}

# ---- completion -------------------------------------------------------------
_ferrix_cache=${XDG_CACHE_HOME:-$HOME/.cache}/zsh
[[ -d $_ferrix_cache ]] || mkdir -p -m 700 $_ferrix_cache
autoload -Uz compinit && compinit -d $_ferrix_cache/zcompdump-$ZSH_VERSION
zstyle ':completion:*' menu select
zstyle ':completion:*' matcher-list 'm:{a-zA-Z}={A-Za-z}' 'r:|[._-]=* r:|=*'
zstyle ':completion:*' group-name ''
zstyle ':completion:*:descriptions' format '%F{blue}%d%f'
zstyle ':completion:*' use-cache on
zstyle ':completion:*' cache-path $_ferrix_cache

# ---- keys: emacs style, plus Home, End, Delete and Ctrl+arrows ----------------
bindkey -e
bindkey '^[[H' beginning-of-line  '^[OH' beginning-of-line
bindkey '^[[F' end-of-line        '^[OF' end-of-line
bindkey '^[[3~' delete-char
bindkey '^[[1;5C' forward-word    '^[[1;5D' backward-word
autoload -Uz up-line-or-beginning-search down-line-or-beginning-search
zle -N up-line-or-beginning-search
zle -N down-line-or-beginning-search
bindkey '^[[A' up-line-or-beginning-search    '^[OA' up-line-or-beginning-search
bindkey '^[[B' down-line-or-beginning-search  '^[OB' down-line-or-beginning-search

# ---- colours ------------------------------------------------------------------
(( $+commands[dircolors] )) && eval "$(dircolors -b)"
zstyle ':completion:*' list-colors ${(s.:.)LS_COLORS}
alias ls='ls --color=auto' ll='ls -lh' la='ls -lAh'
alias grep='grep --color=auto' diff='diff --color=auto' ip='ip -color=auto'

# ---- the prompt -------------------------------------------------------------------
# Line 1: who and where (and the git branch, + for staged, * for changed files)
# Line 2: ❯ to type after, green, or red when the last command failed.
autoload -Uz vcs_info add-zsh-hook
zstyle ':vcs_info:*' enable git
zstyle ':vcs_info:git:*' check-for-changes true
zstyle ':vcs_info:git:*' stagedstr '%F{green}+%f'
zstyle ':vcs_info:git:*' unstagedstr '%F{yellow}*%f'
zstyle ':vcs_info:git:*' formats ' %F{magenta}⎇ %b%f%c%u'
zstyle ':vcs_info:git:*' actionformats ' %F{magenta}⎇ %b%f %F{red}%a%f%c%u'

# Ferrix's own git, also when a Linux box answers git: the prompt asks it each
# time. A box can write in a project, so nothing a repository's own settings
# name is started from here: no hooks, no file watcher, and no marks for
# changes where they name a filter (git would run it to compare files).
zstyle ':vcs_info:git:*:-all-' command /usr/bin/git
_ferrix_vcs() {
    local -x GIT_OPTIONAL_LOCKS=0 GIT_CONFIG_COUNT=2 GIT_CONFIG_KEY_0=core.fsmonitor GIT_CONFIG_VALUE_0=false \
             GIT_CONFIG_KEY_1=core.hooksPath GIT_CONFIG_VALUE_1=/dev/null
    local marks=true
    if [[ -d $_ferrix_box_links && -n $(/usr/bin/git config --local --includes --name-only --get-regexp '^filter\.' 2>/dev/null) ]]; then marks=false; fi
    zstyle ':vcs_info:git:*' check-for-changes $marks
    vcs_info
}

# The box a folder uses (Terminal's button, or: box use NAME), after the path
_ferrix_box_links=$HOME/.local/share/ferrix/box-commands
_ferrix_box_folders=${XDG_CONFIG_HOME:-$HOME/.config}/ferrix/lockers/box-folders
_ferrix_box_tag=
_ferrix_box_here() {
    emulate -L zsh
    _ferrix_box_tag=
    [[ -s $_ferrix_box_folders ]] || return 0
    local letter hue box folder best= here=${PWD:A}
    while IFS=$'\t' read -r letter hue box folder; do
        [[ $here == "$folder" || $here == "$folder"/* ]] && (( $#folder > $#best )) || continue
        best=$folder
        _ferrix_box_tag=" %K{$hue}%F{#ffffff}%B ${letter//\%/%%} %b%f%k %F{cyan}${box//\%/%%}%f"
    done < $_ferrix_box_folders
    return 0
}

_ferrix_first_prompt=1
_ferrix_precmd() {
    _ferrix_vcs
    _ferrix_box_here
    # A blank line between one command's output and the next prompt
    (( _ferrix_first_prompt )) && _ferrix_first_prompt=0 || print
}
add-zsh-hook precmd _ferrix_precmd

if [[ -n $SSH_CONNECTION ]]; then _ferrix_who='%F{cyan}%n@%m%f'; else _ferrix_who='%F{cyan}%n%f'; fi
(( EUID == 0 )) && _ferrix_who='%F{red}%n%f'
PROMPT='${_ferrix_who} %B%F{blue}%~%f%b${_ferrix_box_tag}${vcs_info_msg_0_}'$'\n''%(?.%F{green}.%F{red})❯%f '
RPROMPT=''

# ---- the terminal's title and folder ------------------------------------------------
# Ferrix Terminal names its tabs from these and opens new tabs in the same folder.
_ferrix_osc7() {
    emulate -L zsh
    local LC_ALL=C url= c i
    for (( i = 1; i <= ${#PWD}; i++ )); do
        c=${PWD[i]}
        if [[ $c == [a-zA-Z0-9/._~-] ]]; then url+=$c; else url+=$(printf '%%%02X' "'$c"); fi
    done
    printf '\e]7;file://%s%s\e\\' "${HOST}" "$url"
}
_ferrix_title_idle() { print -Pn '\e]0;%n@%m: %~\a'; _ferrix_osc7 }
_ferrix_title_busy() { print -rn -- $'\e]0;'"${1[1,80]//[[:cntrl:]]/}"$'\a' }
case $TERM in
    xterm*|foot*|alacritty*|kitty*|tmux*|screen*)
        add-zsh-hook precmd _ferrix_title_idle
        add-zsh-hook preexec _ferrix_title_busy ;;
esac

# ---- yours, from Control Panel › Environment & Aliases ------------------------------
# No folder twice in the search path, however often this file is read.
typeset -U path PATH
# (in the path even before the folder is there, so a Terminal already open
# finds a command as soon as it's put in it)
path=($HOME/.local/bin $path)
[[ -r ${XDG_CONFIG_HOME:-$HOME/.config}/ferrix/environment.zsh ]] && source ${XDG_CONFIG_HOME:-$HOME/.config}/ferrix/environment.zsh
[[ -r ${XDG_CONFIG_HOME:-$HOME/.config}/ferrix/aliases.zsh ]] && source ${XDG_CONFIG_HOME:-$HOME/.config}/ferrix/aliases.zsh

# ---- commands from your Linux boxes (Lockers) -----------------------------------------
# What Ferrix doesn't have itself, and a box does: a link for each, last in the
# search path, so Tab, scripts and "which" find them too. The link asks which
# box if two have it, and lets the box see this project while it runs.
if [[ -x /usr/libexec/ferrix/ferrix-box-commands ]]; then
    path+=($_ferrix_box_links)
    # Not there either: installed a moment ago, or one a box can get
    command_not_found_handler() { exec /usr/libexec/ferrix/ferrix-box-commands cmd "$@" }
    # The first time, and after an update: what the boxes have
    if [[ ! -d $_ferrix_box_links && -d $HOME/.local/share/containers/storage ]]; then
        ( /usr/libexec/ferrix/ferrix-box-commands index >/dev/null 2>&1 </dev/null & )
    fi
    # A program built in a box may need newer parts than Ferrix has: when one
    # named by its path ends at once, see if that's why, and offer the box
    _ferrix_ran=()
    _ferrix_note_run() {
        emulate -L zsh
        _ferrix_ran=()
        local -a words=(${(z)1})
        [[ ${words[1]} == */* ]] || return 0
        # With variables, patterns or pipes the words here aren't what it got
        if [[ $1 == *[\$\*\?\|\&\;\<\>\(\)\{\}\[\`]* ]]; then _ferrix_ran=(--tell ${(Q)words[1]}); else _ferrix_ran=("${(@Q)words}"); fi
    }
    _ferrix_missed() {
        local st=$?
        if (( $#_ferrix_ran && (st == 1 || st == 127) )); then
            /usr/libexec/ferrix/ferrix-box-commands missed "${_ferrix_ran[@]}"
        fi
        _ferrix_ran=()
    }
    add-zsh-hook preexec _ferrix_note_run
    precmd_functions=(_ferrix_missed $precmd_functions)
    # New commands since the last prompt
    zmodload -F zsh/stat b:zstat 2>/dev/null
    _ferrix_box_links_time=
    _ferrix_box_rehash() {
        local -a t
        zstat -A t +mtime -- $_ferrix_box_links 2>/dev/null
        [[ $t[1] == $_ferrix_box_links_time ]] || { _ferrix_box_links_time=$t[1]; rehash }
    }
    add-zsh-hook precmd _ferrix_box_rehash
    # Tab after "box"
    _ferrix_box_words() {
        local -a found
        local tool=/usr/libexec/ferrix/ferrix-box-commands
        if (( CURRENT == 2 )); then
            found=(${(f)"$($tool words)"}); compadd -J boxes -X 'Your boxes' -a found
            found=(use see help); compadd -J words -a found
        elif [[ $words[2] == use ]]; then
            found=(${(f)"$($tool words)"} usual); compadd -a found
        elif [[ $words[2] == see ]]; then
            _files -/
        elif (( CURRENT == 3 )); then
            found=(${(f)"$($tool words $words[2])"}); compadd -a found
        else
            words=("${(@)words[3,-1]}"); (( CURRENT -= 2 )); _normal
        fi
    }
    compdef _ferrix_box_words box
fi

# ---- suggestions and highlighting (from Debian's packages) ----------------------------
if [[ -r /usr/share/zsh-autosuggestions/zsh-autosuggestions.zsh ]]; then
    ZSH_AUTOSUGGEST_STRATEGY=(history completion)
    ZSH_AUTOSUGGEST_HIGHLIGHT_STYLE='fg=8'
    source /usr/share/zsh-autosuggestions/zsh-autosuggestions.zsh
fi
# Highlighting goes last, so it sees every widget defined above
if [[ -r /usr/share/zsh-syntax-highlighting/zsh-syntax-highlighting.zsh ]]; then
    source /usr/share/zsh-syntax-highlighting/zsh-syntax-highlighting.zsh
fi
unset _ferrix_cache
