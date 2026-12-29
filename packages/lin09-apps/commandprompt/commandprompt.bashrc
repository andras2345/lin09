# Lin09 Command Prompt: bash as usual, plus the commands that Windows users know. Read by lin09-commandprompt only.
[ -f ~/.bashrc ] && . ~/.bashrc

PS1='\u@\h \w> '
[ "$(id -u)" = 0 ] && PS1='\u@\h \w# '

# "dir" the way it looks in Windows
_lin09_dir() {
    local place=${1:-.} files=0 folders=0 bytes=0 kind size when name
    [ -e "$place" ] || { echo "File Not Found"; return 1; }
    printf '\n Directory of %s\n\n' "$(realpath -- "$place")"
    while IFS=$'\t' read -r -d '' kind size when name; do
        if [ "$kind" = d ]; then
            printf '%s    <DIR>          %s\n' "$when" "$name"; folders=$((folders + 1))
        else
            printf "%s %18s %s\n" "$when" "$(printf "%'d" "$size")" "$name"; files=$((files + 1)); bytes=$((bytes + size))
        fi
    done < <(find -L "$place" -maxdepth 1 ! -name '.*' -printf '%y\t%s\t%Tm/%Td/%TY  %TI:%TM %Tp\t%f\0' 2> /dev/null | sort -z -t $'\t' -k4 -f)
    printf "%16d File(s) %'14d bytes\n%16d Dir(s)  %'14d bytes free\n\n" "$files" "$bytes" "$folders" "$(df --output=avail -B1 -- "$place" | tail -1)"
}

_lin09_help() {
    cat << 'TEXT'

These commands work as in Windows. On the right: the Linux command behind it.

  CD         Changes the current folder.                cd
  CLS        Clears the window.                         clear
  COPY       Copies files.                              cp -i
  DEL        Deletes files. They skip the Recycle Bin.  rm -i
  DIR        Shows the files and folders in a folder.   ls -l
  EXIT       Closes the Command Prompt.                 exit
  FINDSTR    Searches for words in files.               grep
  IPCONFIG   Shows the addresses of this computer.      ip address
  MD         Creates a folder.                          mkdir -p
  MOVE       Moves files.                               mv -i
  RD         Removes an empty folder.                   rmdir
  REN        Renames a file.                            mv -i
  START      Opens a file, folder or address.           xdg-open
  SYSTEMINFO Shows facts about this computer.           hostnamectl
  TASKKILL   Ends a process by its number or name.      kill, pkill
  TASKLIST   Shows the running processes.               ps
  TYPE       Shows what is in a text file.              cat
  VER        Shows the version of Lin09.                cat /etc/os-release

For more on a Linux command, type its name and --help, such as "ls --help".

TEXT
}
_lin09_kill() {
    case $1 in
        '' | '/?') echo "TASKKILL NUMBER or TASKKILL NAME" ;;
        *[!0-9]*) pkill -x -- "$1" ;;
        *) kill -- "$1" ;;
    esac
}

# only for what is typed here; scripts are not touched
alias cls='clear' copy='cp -iv' del='rm -iv' erase='rm -iv' dir='_lin09_dir' findstr='grep --color=auto' help='_lin09_help' ipconfig='ip -c address' \
      md='mkdir -pv' move='mv -iv' rd='rmdir -v' ren='mv -iv' rename='mv -iv' start='xdg-open' systeminfo='hostnamectl' taskkill='_lin09_kill' \
      tasklist='ps -eo comm:32,pid,user,rss --sort=comm' tracert='tracepath' type='cat' ver='echo; echo "$_lin09_version"; echo' 'cd..=cd ..'

_lin09_version="Lin09 [Version $(. /etc/os-release 2> /dev/null; echo "${VERSION:-1.0}")]"
if [ -z "$LIN09_PROMPT_QUIET" ]; then
    echo "$_lin09_version"
    echo "Built on Fedora Linux. Type \"help\" for a list of commands."
    echo
fi
unset LIN09_PROMPT_QUIET
