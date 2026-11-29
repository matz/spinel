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

title = "spinel-title-#{$$} one two"
p Process.setproctitle(title) == title
p `ps -o command= -p #{$$}`.strip == title
p Process.argv0 == $0
class Title
  def to_str = "from-to_str"
end
p Process.setproctitle(Title.new).class
p `ps -o command= -p #{$$}`.strip
begin
  Process.setproctitle(42)
rescue TypeError => e
  p e.message
end
long = "x" * 4000
Process.setproctitle(long)
shown = `ps -o command= -p #{$$}`.strip
p [shown.length < long.length, shown.delete("x").empty?]
