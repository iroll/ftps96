"""
Interactive FTPS control-plane REPL

Goal:
- Reuse a single explicit FTPS connection
- Implement protocol-pure commands
- Tab completion
- Progress bar
- Flat, ugly, honest

"""

import sys
import getpass
import shlex
from ftplib import FTP_TLS
import os
import readline


# ============================
# helpers: argument parsing
# ============================

def parse_target(arg: str):
    """
    Accepts:
      user@host
      user@host:port
      user:password@host
      user:password@host:port

    Returns:
      user, host, port, password_or_None

    Yes, this is insecure. That is the point.
    """
    if "@" not in arg:
        raise ValueError("Expected user@host[:port] or user:password@host[:port]")

    creds, hostpart = arg.split("@", 1)
    if not hostpart:
        raise ValueError("Invalid host")

    if ":" in hostpart:
        host, port_str = hostpart.rsplit(":", 1)
        if not port_str.isdigit():
            raise ValueError("Invalid port")
        port = int(port_str)
    else:
        host = hostpart
        port = 21

    if not host:
        raise ValueError("Invalid host")

    if ":" in creds:
        user, password = creds.split(":", 1)
        if not user:
            raise ValueError("Invalid user")
        return user, host, port, password
    else:
        user = creds
        if not user:
            raise ValueError("Invalid user")
        return user, host, port, None


# ============================
# helpers: FTPS connect
# ============================

def connect_ftps(user, host, port, password):
    ftps = FTP_TLS()
    print(f"Connecting to {host}...")
    ftps.connect(host, port, timeout=10)

    print("Negotiating TLS...")
    ftps.auth()        # AUTH TLS
    ftps.prot_p()      # Protect data channel

    print("Logging in...")
    ftps.login(user, password)
    ftps.set_pasv(True)

    return ftps


# ============================
# helpers: LIST parsing / display
# ============================

def do_list(ftps):
    entries = []

    def collect(line):
        entries.append(line)

    ftps.retrlines("LIST", collect)

    for line in entries:
        print(line)

    return entries


# ============================
# helpers: RETR single file
# ============================


def do_retr(ftps, remote_name, local_name):
    transferred = 0

    def on_chunk(chunk):
        nonlocal transferred
        transferred += len(chunk)
        if transferred % (1024 * 1024) < len(chunk):  # ~1MB heartbeat
            print(".", end="", flush=True)
        f.write(chunk)

    with open(local_name, "wb") as f:
        ftps.retrbinary(f"RETR {remote_name}", on_chunk)
    print()


# ============================
# helpers: STOR single file
# ============================

def do_stor(ftps, local_name, remote_name):
    transferred = 0

    def on_chunk(chunk):
        nonlocal transferred
        transferred += len(chunk)
        if transferred % (1024 * 1024) < len(chunk):  # ~1MB heartbeat
            print(".", end="", flush=True)
        return chunk

    with open(local_name, "rb") as f:
        ftps.storbinary(f"STOR {remote_name}", f, callback=on_chunk)
    print()


# ============================
# main
# ============================

def main():
    if len(sys.argv) != 2:
        print("usage: python ftps.py user:password@host:port")
        sys.exit(1)

    try:
        user, host, port, password = parse_target(sys.argv[1])
    except ValueError as e:
        print(e)
        sys.exit(1)

    if password is None:
        password = getpass.getpass(f"Password for {user}@{host}:{port}: ")

    try:
        ftps = connect_ftps(user, host, port, password)
    except Exception as e:
        print(f"FTPS error during connect/login: {e}")
        sys.exit(1)

    try:
        remote_cwd = ftps.pwd()
        print(f"Connected. Remote PWD = {remote_cwd}")
    except Exception as e:
        print(f"PWD failed: {e}")
        ftps.quit()
        sys.exit(1)

    # ----------------------------
    # REPL
    # ----------------------------

    list_cache = []
    # track rename state
    rename_from = None

    def _extract_name_from_list_line(line):
        # Typical UNIX LIST format: perms links owner group size mon day time/year NAME...
        # Split into at most 9 fields so the final field preserves spaces in NAME.
        parts = line.split(None, 8)
        if len(parts) >= 9:
            return parts[8]
        return parts[-1] if parts else ""

    def completer(text, state):
        buffer = readline.get_line_buffer()
        beg = getattr(readline, "get_begidx", lambda: 0)()
        # Completing the first token (command) if cursor is within token 0.
        completing_cmd = (beg == 0)

        if completing_cmd:
            t = text.upper()
            cmds = ["QUIT", "?", "HELP", "FEAT", "PWD", "LIST", "CWD", "CDUP", "RETR", "STOR", "RNFR", "RNTO", "MKD", "RMD", "DELE", "SIZE", "SYST", "LPWD", "LCWD"]
            options = [c for c in cmds if c.startswith(t)]
        else:
            # Argument completion uses the last LIST cache, preserving spaces.
            raw_names = [_extract_name_from_list_line(e) for e in list_cache]
            options = []
      
            # Strip leading quotes from text for matching purposes
            match_text = text.lstrip('"').lstrip("'")

            for name in raw_names:
                if not name:
                    continue
                if not name.startswith(match_text):
                    continue
                # If the candidate has spaces and the user isn't already quoting, return a quoted token.
                if (" " in name) and (not (text.startswith('"') or text.startswith("'"))):
                    options.append(shlex.quote(name))
                else:
                    options.append(name)

        try:
            return options[state]
        except IndexError:
            return None

    readline.set_completer(completer)
    # macOS often uses libedit; support both binding styles.
    try:
        readline.parse_and_bind("tab: complete")
    except Exception:
        pass
    try:
        readline.parse_and_bind("bind ^I rl_complete")
    except Exception:
        pass

    while True:
        try:
            line = input("ftps> ")
        except EOFError:
            print()
            break

        line = line.strip()
        if not line:
            continue

        try:
            tokens = shlex.split(line)
        except ValueError as e:
            print(f"Parse error: {e}")
            continue

        cmd = tokens[0].upper()
        args = tokens[1:]

        # ---- QUIT ----
        if cmd == "QUIT":
            break

        # ---- ? (LOCAL HELP) ----
        elif cmd == "?":
            print("Available commands:")
            print("  ?             - Show client help")
            print("  PWD           - Print working directory")
            print("  LIST          - List directory contents")
            print("  CWD <dir>     - Change working directory")
            print("  CDUP          - Change to parent directory")
            print("  RETR <file>   - Retrieve (download) file")
            print("  STOR <file>   - Store (upload) file")
            print("  RNFR <old>    - Rename from (specify old filename)")
            print("  RNTO <new>    - Rename to (specify new filename)")
            print("  DELE <file>   - Delete file")
            print("  MKD <dir>     - Create directory")
            print("  RMD <dir>     - Remove directory")
            print("  SYST          - Show remote system type")
            print("  FEAT          - Request features from server")
            print("  LPWD          - Print local working directory")
            print("  LCWD <dir>    - Change local working directory")
            print("  HELP          - Request help from server")
            print("  QUIT          - Close connection and exit")
                
        # ---- HELP ----
        elif cmd == "HELP":
            # HELP with no args sends "HELP", with args sends "HELP <command>"
            try:
                if len(args) == 0:
                    response = ftps.sendcmd("HELP")
                else:
                    response = ftps.sendcmd(f"HELP {args[0]}")
                print(response)
            except Exception as e:
                print(f"HELP failed: {e}")

        # ---- PWD ----
        elif cmd == "PWD":
            print(remote_cwd)

        # ---- LIST ----
        elif cmd == "LIST":
            try:
                list_cache = do_list(ftps)
            except Exception as e:
                print(f"LIST failed: {e}")

        # ---- CWD ----
        elif cmd == "CWD":
            if len(args) != 1:
                print("Usage: CWD <dir>")
                continue
            try:
                ftps.cwd(args[0])
                remote_cwd = ftps.pwd()
                print(f"Remote PWD = {remote_cwd}")
            except Exception as e:
                print(f"CWD failed: {e}")

        # ---- CDUP ----
        elif cmd == "CDUP":
            try:
                ftps.cwd('..')
                remote_cwd = ftps.pwd()
                print(f"Remote PWD = {remote_cwd}")
            except Exception as e:
                print(f"CDUP failed: {e}")

        # ---- RETR ----
        elif cmd == "RETR":
            if len(args) != 1:
                print("Usage: RETR <filename>")
                continue
            name = args[0]
            try:
                print(f"Retrieving {name}...")
                do_retr(ftps, name, name)
                print(f"Saved to ./{name}")
            except Exception as e:
                print(f"RETR failed: {e}")

        # ---- STOR ----
        elif cmd == "STOR":
            if len(args) != 1:
                print("Usage: STOR <filename>")
                continue
            name = args[0]
            if not os.path.isfile(name):
                print("550 Local file does not exist.")
                continue
            try:
                print(f"Storing {name}...")
                do_stor(ftps, name, name)
                print(f"Uploaded {name}")
            except Exception as e:
                print(f"STOR failed: {e}")
            
        # ---- RNFR ----
        elif cmd == "RNFR":
            if len(args) != 1:
                print("Usage: RNFR <oldfilename>")
                continue
            try:
                response = ftps.sendcmd(f"RNFR {args[0]}")
                rename_from = args[0]
                print(f"350 Ready for RNTO (renaming {args[0]})")
            except Exception as e:
                rename_from = None
                print(f"RNFR failed: {e}")

        # ---- RNTO ----
        elif cmd == "RNTO":
            if len(args) != 1:
                print("Usage: RNTO <newfilename>")
                continue
            if rename_from is None:
                print("503 RNFR required first")
                continue
            try:
                response = ftps.sendcmd(f"RNTO {args[0]}")
                print(f"Renamed {rename_from} to {args[0]}")
                rename_from = None
            except Exception as e:
                print(f"RNTO failed: {e}")
                rename_from = None
                
        # ---- DELE ----
        elif cmd == "DELE":
            if len(args) != 1:
                print("Usage: DELE <filename>")
                continue
            try:
                response = ftps.sendcmd(f"DELE {args[0]}")
                print(response)
            except Exception as e:
                print(f"DELE failed: {e}")

        # ---- MKD ----
        elif cmd == "MKD":
            if len(args) != 1:
                print("Usage: MKD <dirname>")
                continue
            try:
                response = ftps.sendcmd(f"MKD {args[0]}")
                print(response)
            except Exception as e:
                print(f"MKD failed: {e}")

        # ---- RMD ----
        elif cmd == "RMD":
            if len(args) != 1:
                print("Usage: RMD <dirname>")
                continue
            try:
                response = ftps.sendcmd(f"RMD {args[0]}")
                print(response)
            except Exception as e:
                print(f"RMD failed: {e}")

        # ---- SIZE ----
        elif cmd == "SIZE":
            if len(args) != 1:
                print("Usage: SIZE <filename>")
                continue
            try:
                response = ftps.sendcmd(f"SIZE {args[0]}")
                print(response)
            except Exception as e:
                print(f"SIZE failed: {e}")

        # ---- FEAT ----
        elif cmd == "FEAT":
            try:
                response = ftps.sendcmd("FEAT")
                print(response)
            except Exception as e:
                print(f"FEAT failed: {e}")

        # ---- SYST ----
        elif cmd == "SYST":
            try:
                response = ftps.sendcmd("SYST")
                print(response)
            except Exception as e:
                print(f"SYST failed: {e}")

        # ---- LOCAL COMMANDS ----

        # ---- LPWD ----
        elif cmd == "LPWD":
            print(os.getcwd())

        # ---- LCWD ----
        elif cmd == "LCWD":
            try:
                os.chdir(args[0])
                print(f"Local CWD = {os.getcwd()}")
            except Exception as e:
                print(f"LCWD failed: {e}")

        else:
            print("502 Command not implemented.")

    # ----------------------------
    # shutdown
    # ----------------------------

    print("Closing connection...")
    try:
        ftps.quit()
    except Exception:
        pass
    print("Done.")

if __name__ == "__main__":
    main()
