require "tmpdir"

# A blocking File#flock lets a trap proc run while it waits, and a default
# SIGINT raises Interrupt in it, as CRuby's does. They used to wait for the
# lock first.
$stdout.sync = true
me = Process.pid
path = File.join(Dir.tmpdir, "sp_trap_runs_during_flock_#{me}.lock")
File.write(path, "")

def held_by_child(path, sig)
  r, w = IO.pipe
  pid = fork do
    r.close
    File.open(path) do |f|
      f.flock(File::LOCK_EX)
      w.puts "held"
      sleep 0.2
      Process.kill(sig, Process.ppid)
      sleep 0.4
      puts "child unlocks"
    end
  end
  w.close
  r.gets
  r.close
  pid
end

pid = held_by_child(path, :INT)
begin
  File.open(path) { |f| f.flock(File::LOCK_EX); puts "locked" }
rescue Interrupt => e
  puts "rescued #{e.class}"
end
Process.wait pid

trap(:USR1) { puts "trap ran" }
pid = held_by_child(path, :USR1)
File.open(path) { |f| p f.flock(File::LOCK_EX); puts "locked after the child" }
Process.wait pid
File.delete(path)
