#!/usr/bin/env ruby
require "open3"
require "tmpdir"
require_relative "boxed_arms_check"

checks = 0
check = lambda do |label, ok|
  abort "boxed_arms_check_test: FAIL: #{label}" unless ok
  checks += 1
end

all_forms = %w[0 0b 1 1b 2 2b]
lines = all_forms.map { |f| "iom each #{f}" } + ["iom getc 1", "iom getc 1b"]
check.("a name whose calls all raise has no arm", BoxedArmsCheck.no_arm(lines) == ["each"])
check.("a name with one call that runs has an arm", !BoxedArmsCheck.no_arm(lines).include?("getc"))
wait = %w[1 1b 2 2b].map { |f| "iom wait_readable #{f}" }
check.("the forms left out for a blocking call are not needed",
       BoxedArmsCheck.no_arm(wait) == ["wait_readable"])
split = %w[0 0b 1].map { |f| "statm size #{f}" } + %w[1b 2 2b].map { |f| "filem size #{f}" }
check.("calls on two receivers are counted apart", BoxedArmsCheck.no_arm(split).empty?)

check.("a known gap passes", BoxedArmsCheck.problems(lines, [], ["each"]).empty?)
check.("a name with no arm fails",
       BoxedArmsCheck.problems(lines, [], []) ==
         ["IO#each: in a boxed respond_to? list, and a boxed IO raises NoMethodError for it"])
check.("a known gap with an arm fails",
       BoxedArmsCheck.problems([], [], ["each"]) ==
         ["IO#each: in KNOWN_GAPS and a boxed IO runs it; remove it from KNOWN_GAPS"])
check.("a name Ruby rejects on its receiver fails",
       BoxedArmsCheck.problems([], lines, []).first.start_with?("IO#each: NoMethodError under"))

check.("an operator is called through send", BoxedArmsCheck.call_text("<=", 1, false) == "x.send(:<=, 0)")
check.("a setter is called through send", BoxedArmsCheck.call_text("sync=", 1, true) == "x.send(:sync=, 0) { |*a| }")
check.("a predicate is called directly", BoxedArmsCheck.call_text("eof?", 0, false) == "x.eof?()")

rt = <<~C
  static const char *const iom[] = { "getc", "<<", NULL };
  static const char *const statm[] = { "size", NULL };
C
probes = BoxedArmsCheck.probes(rt)
check.("each listed name is probed on its list's receiver",
       probes == [["iom", "getc", "pipe"], ["iom", "<<", "pipe"], ["statm", "size", "stat"]])
_, st = Open3.capture2e(RbConfig.ruby, "-c", stdin_data: BoxedArmsCheck.program(probes, "/nonexistent"))
check.("the probe program is valid Ruby", st.success?)
bad = %(static const char *const serverm[] = { "send", NULL };\n)
begin
  BoxedArmsCheck.probes(bad)
  check.("a list with names and no receiver raises", false)
rescue RuntimeError => e
  check.("a list with names and no receiver raises", e.message.include?("serverm"))
end

# run_lines: the deadline and the process-group kill, on a child that
# writes its pid to a file. That pid is a grandchild: once killed it is
# reparented to PID 1 (or a subreaper), and where PID 1 does not reap (in a
# container), it stays a zombie that kill(0) still finds, so a zombie counts
# as gone.
defunct = lambda do |pid|
  stat = "/proc/#{pid}/stat"
  if File.exist?(stat)
    File.read(stat).rpartition(")").last.split.first == "Z"
  else
    `ps -o stat= -p #{pid}`.start_with?("Z")
  end
rescue SystemCallError
  false
end
gone = lambda do |pidfile|
  pid = File.read(pidfile).to_i
  20.times do
    Process.kill(0, pid)
    return true if defunct.(pid)
    sleep 0.1
  end
  false
rescue Errno::ESRCH
  true
end
timed_out = lambda do |cmd, limit|
  BoxedArmsCheck.run_lines(cmd, ".", limit)
  false
rescue RuntimeError => e
  e.message.include?("ran past #{limit} seconds")
end
Dir.mktmpdir("boxed-arms-test") do |dir|
  pf = File.join(dir, "pid")
  check.("a normal command returns its output", BoxedArmsCheck.run_lines(["echo", "a b"], ".") == ["a b"])
  t0 = Process.clock_gettime(Process::CLOCK_MONOTONIC)
  check.("a parent past the limit raises",
         timed_out.(["sh", "-c", 'sleep 30 & echo $! > "$1"; wait', "sh", pf], 1))
  check.("the parent's child is killed with it", gone.(pf))
  File.delete(pf)
  check.("an exited parent whose child holds the output raises",
         timed_out.(["sh", "-c", '(sleep 30 & echo $! > "$1"); echo done', "sh", pf], 1))
  check.("the child holding the output is killed", gone.(pf))
  File.delete(pf)
  th = Thread.new do
    BoxedArmsCheck.run_lines(["sh", "-c", 'sleep 30 & echo $! > "$1"; wait', "sh", pf], ".", 30)
  rescue Interrupt
    :interrupted
  end
  sleep 0.1 until File.size?(pf)
  th.raise(Interrupt)
  check.("an interrupt reaches run_lines", th.join(5)&.value == :interrupted)
  check.("an interrupt kills the group", gone.(pf))
  zombie = Process.spawn("sh", "-c", "exit 0", pgroup: true)
  exited = 50.times.any? { defunct.(zombie) || (sleep 0.1; false) }
  killed = begin BoxedArmsCheck.kill_group(zombie); true; rescue SystemCallError; false; end
  Process.wait(zombie)
  check.("the group's member has exited, unreaped", exited)
  check.("a group of exited, unreaped members is already dead", killed)
  check.("the timeouts take seconds", Process.clock_gettime(Process::CLOCK_MONOTONIC) - t0 < 15)
end

# the answer macOS gives for such a group, on every platform
eperm = lambda do |_sig, _pid|
  raise Errno::EPERM
end
kill = Process.method(:kill)
Process.define_singleton_method(:kill, &eperm)
begin
  check.("kill_group takes EPERM as a dead group",
         (begin BoxedArmsCheck.kill_group(1); true; rescue SystemCallError; false; end))
ensure
  Process.define_singleton_method(:kill, kill)
end

with_ref = lambda do |val|
  old = ENV["REF_RUBY"]
  val ? ENV["REF_RUBY"] = val : ENV.delete("REF_RUBY")
  BoxedArmsCheck.ref_ruby
ensure
  ENV["REF_RUBY"] = old
end
check.("REF_RUBY unset is this Ruby", with_ref.(nil) == [RbConfig.ruby])
check.("REF_RUBY's arguments are split off", with_ref.("ruby -W0") == ["ruby", "-W0"])
check.("a relative REF_RUBY resolves against the caller's directory",
       with_ref.("../bin/ruby --disable-gems") == [File.expand_path("../bin/ruby"), "--disable-gems"])

puts "boxed_arms_check_test: #{checks} checks passed"
