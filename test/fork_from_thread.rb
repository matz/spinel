# A fork made by a thread other than the main thread goes on in the child
# with that thread as its main thread and no other, as CRuby's does: its
# locals, name and held Mutexes are the child's main thread's, the child
# makes threads, queues, pipes and traps of its own, and the child ends
# when the thread's body does, through the at_exit hooks, or by an exit
# in it with that status, or by an uncaught raise with 1. Kernel#fork with
# a block and Process.daemon there work the same.
$stdout.sync = true
$ppid = Process.pid
at_exit { puts "at_exit #{Process.pid == $ppid ? 'parent' : 'child'}" }
m = Mutex.new
bg = 3.times.map { |i| Thread.new { a = []; 5000.times { |j| a << "s#{j}" }; a.size + i } }
t = Thread.new do
  Thread.current[:who] = "worker"
  Thread.current.name = "wk"
  m.lock
  pid = fork
  if pid.nil?
    puts "c: #{Thread.current[:who]} #{Thread.current.name} #{Thread.main == Thread.current} #{Thread.list.size}"
    puts "c owned #{m.owned?}"
    m.unlock
    q = Queue.new
    th = 3.times.map { |i| Thread.new { sleep 0.01 * i; q << i } }
    th.each(&:join)
    puts "c q #{3.times.map { q.pop }.sort}"
    h = {}
    50000.times { |i| h[i % 3000] = "v#{i}" * 2 }
    GC.start
    puts "c h #{h.size}"
    r, w = IO.pipe
    th2 = Thread.new { r.gets }
    w.puts "hi"
    puts "c pipe #{th2.value}"
    Signal.trap("USR1") { puts "c trap" }
    Process.kill("USR1", Process.pid)
    sleep 0.05
    exit 7
  end
  m.unlock
  Process.wait(pid)
  puts "p status #{$?.exitstatus} owned=#{m.owned?}"
  pid = fork
  if pid.nil?
    $stderr.reopen(File::NULL)
    raise "dies"
  end
  Process.wait(pid)
  puts "p raise status #{$?.exitstatus}"
  pid = fork
  if pid.nil?
    puts "c runs on"
    next :done   # the body ends, and with it the child
  end
  Process.wait(pid)
  puts "p end status #{$?.exitstatus}"
  pid = fork { puts "c block #{Thread.list.size} #{Thread.new { 6 * 7 }.value}" }
  Process.wait(pid)
  puts "p block status #{$?.exitstatus}"
  :ok
end
p t.value, bg.map(&:value).sum
r, w = IO.pipe
Thread.new do
  pid = fork do
    r.close
    Process.daemon(true, true)
    w.puts "daemon #{Thread.list.size} #{Thread.new { 5 }.value}"
    w.close
    exit!(0)
  end
  w.close
  Process.wait(pid)
end.join
puts r.read
