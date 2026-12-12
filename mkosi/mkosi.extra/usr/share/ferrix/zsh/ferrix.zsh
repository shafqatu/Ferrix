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

_ferrix_first_prompt=1
_ferrix_precmd() {
    vcs_info
    # A blank line between one command's output and the next prompt
    (( _ferrix_first_prompt )) && _ferrix_first_prompt=0 || print
}
add-zsh-hook precmd _ferrix_precmd

if [[ -n $SSH_CONNECTION ]]; then _ferrix_who='%F{cyan}%n@%m%f'; else _ferrix_who='%F{cyan}%n%f'; fi
(( EUID == 0 )) && _ferrix_who='%F{red}%n%f'
PROMPT='${_ferrix_who} %B%F{blue}%~%f%b${vcs_info_msg_0_}'$'\n''%(?.%F{green}.%F{red})❯%f '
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
# Commands from Linux boxes: Lockers puts a small script for each in ~/.local/bin
# (in the path even before Lockers makes the folder, so a Terminal already open
# finds a box's command as soon as it's there)
path=($HOME/.local/bin $path)
[[ -r ${XDG_CONFIG_HOME:-$HOME/.config}/ferrix/environment.zsh ]] && source ${XDG_CONFIG_HOME:-$HOME/.config}/ferrix/environment.zsh
[[ -r ${XDG_CONFIG_HOME:-$HOME/.config}/ferrix/aliases.zsh ]] && source ${XDG_CONFIG_HOME:-$HOME/.config}/ferrix/aliases.zsh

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
