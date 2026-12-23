# The descriptors of the runtime in a host build: a program that gets no
# signal keeps the low numbers, and IO.for_fd refuses those that the runtime
# holds. Each case is a process with no other descriptor open.
# Only make test-host runs this file.
require "rbconfig"

CLOSE = "(3..200).each { |i| IO.for_fd(i).close rescue nil }; "

CASES = {
  "the first free descriptor has one digit" => "p File.open(File::NULL, &:fileno) < 10",
  "sh writes to it" => "r, w = IO.pipe; spawn('sh', '-c', %(echo hi >&\#{w.fileno}), w => w); w.close; p r.read",
  "closed from 3 to 60" => "(3..60).each { |i| IO.for_fd(i).close rescue nil }; puts 'end'",
  "closed, then a thread" => CLOSE + "p Thread.new { sleep 0.05; 5 }.value",
  "closed, then a signal" => CLOSE + "begin; Process.kill(:INT, $$); sleep 5; rescue Interrupt => e; p e.class; end",
  "closed, then a trap" => CLOSE + "n = 0; trap(:USR1) { n = 1 }; Process.kill(:USR1, $$); sleep 0.01 until n == 1; p n",
  "closed, then files and a signal" => CLOSE + "r = Array.new(60) { IO.pipe }; " \
                                               "begin; Process.kill(:INT, $$); sleep 5; rescue Interrupt; end; " \
                                               "p r.sum { |a, w| w.close; a.read.size }",
}

CASES.map { |name, code|
  Thread.new do
    r, w = IO.pipe
    pid = spawn(RbConfig.ruby, "-e", code, out: w, err: File::NULL)
    w.close
    limit = Thread.new { sleep 60; Process.kill(:KILL, pid) }
    out = r.read
    status = Process.wait2(pid).last
    limit.kill
    [name, out, status.exitstatus, status.termsig]
  end
}.each { |t| p t.value }
