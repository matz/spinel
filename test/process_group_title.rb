# Process.getpgid, setpgid and setsid are the system calls, with CRuby's
# Errno where one fails; Process.setproctitle renames the process in the
# listing of ps and answers the title, and Process.argv0 keeps the name
# the program started with.
pid = spawn("sleep", "3", pgroup: true)
p Process.getpgid(pid) == pid
p Process.getpgid(0) == Process.getpgrp
p Process.getpgid(Process.pid) == Process.getpgrp
Process.kill(:TERM, pid)
Process.wait(pid)
begin
  Process.getpgid(pid)
rescue Errno::ESRCH => e
  p [e.class, e.message]
end
begin
  Process.setpgid(pid, pid)
rescue Errno::ESRCH => e
  p e.class
end
# this process in a group of its own, then a session it cannot start as a leader
p Process.setpgid(0, 0)
p Process.getpgid(0) == Process.pid
begin
  Process.setsid
rescue Errno::EPERM => e
  p [e.class, e.message]
end

# the title ps shows; the ps of FreeBSD and OpenBSD adds " (comm)" to a changed title,
# and OpenBSD's setproctitle(3) puts "comm: " before it; -ww keeps a long title whole
def ps_title
  comm = File.basename(`ps -ww -o comm= -p #{$$}`.strip)
  `ps -ww -o command= -p #{$$}`.strip.delete_suffix(" (#{comm})").delete_prefix("#{comm}: ")
end
title = "spinel-title-#{$$} one two"
p Process.setproctitle(title) == title
p ps_title == title
p Process.argv0 == $0
class Title
  def to_str = "from-to_str"
end
p Process.setproctitle(Title.new).class
p ps_title
begin
  Process.setproctitle(42)
rescue TypeError => e
  p e.message
end
long = "x" * 4000
Process.setproctitle(long)
shown = ps_title
p [shown.length < long.length, shown.delete("x").empty?]
