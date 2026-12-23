# SIGINT and SIGTERM with no trap in a host build, where the raise can not
# reach the main thread: the program ends by the signal, after a second in
# Fluxpinel. A program that gets the raise late, or that takes longer than a
# second after it, goes on. Each case is a process, and they run side by side.
# Only make test-host runs this file.
require "rbconfig"
require "tmpdir"

LOCK = File.open(File.join(Dir.tmpdir, "fx_signal_watch.#{Process.pid}"), "w")
at_exit { File.unlink(LOCK.path) }
LOCK.flock(File::LOCK_EX)

HEAD = <<~'RUBY'
  $stdout.sync = true
  def ready = puts("ready")
  def locked = File.open(ENV["FX_LOCK"]) { |f| f.flock(File::LOCK_EX) }
  def caught
    yield
    puts "not interrupted"
  rescue Interrupt, SignalException => e
    puts "got #{e.class}"
  end
RUBY

CASES = {
  "main in a C call" => "ready; locked",
  "main in a C call beside a thread" => "Thread.new { sleep }; ready; locked",
  "a thread in a C call" => "Thread.new { locked }; sleep 0.2; ready; sleep",
  "the child of a fork in a C call" => "pid = fork { ready; locked }; trap(:INT, 'IGNORE'); trap(:TERM, 'IGNORE'); " \
                                       "p Process.wait2(pid).last.termsig",
  "a DEFAULT after a trap" => "trap(:INT) { }; trap(:INT, 'DEFAULT'); trap(:TERM, 'DEFAULT'); ready; locked",
  "a slow rescue" => "caught { ready; sleep }; sleep 1.5; puts 'end'",
  "a slow ensure" => "caught { begin; ready; sleep; ensure; sleep 1.5; puts 'ensure'; end }",
  "a Mutex of another thread" => "m = Mutex.new; Thread.new { m.synchronize { sleep 2 } }; sleep 0.2; " \
                                 "caught { ready; begin; sleep; ensure; m.synchronize { puts 'locked' }; end }",
  "a mask" => "caught { Thread.handle_interrupt(Interrupt => :never, SignalException => :never) { ready; sleep 1.7; puts 'masked' } }",
  "set_backtrace" => "class E < StandardError; def set_backtrace(b); ready; sleep 1.7; puts 'method ends'; super; end; end; " \
                     "caught { begin; raise E; rescue E; puts 'rescued'; end }",
  "a slow trap block" => "trap(:USR1) { ready; sleep 1.7 }; caught { Process.kill(:USR1, $$); sleep }; " \
                          "sleep 1.7; puts 'end'",
  "a slow trap block beside a thread" => "Thread.new { sleep }; trap(:USR1) { ready; sleep 1.7 }; " \
                                         "caught { Process.kill(:USR1, $$); sleep }; sleep 1.7; puts 'end'",
  "at_exit with no rescue" => "at_exit { puts 'first' }; at_exit { ready; sleep }",
  "at_exit in the child of a fork" => "pid = fork { at_exit { ready; sleep } }; trap(:INT, 'IGNORE'); trap(:TERM, 'IGNORE'); " \
                                      "p Process.wait2(pid).last.termsig",
  "a trap" => "trap(:INT) { puts 'trapped' }; trap(:TERM) { puts 'trapped' }; ready; sleep 0.5; sleep 1.5; puts 'end'",
  "threads that compute" => "6.times { Thread.new { i = 0; loop { i += 1 } } }; caught { ready; sleep }; sleep 1.2; puts 'end'; exit!(0)",
}

def start(code, signal, again)
  out, w = IO.pipe
  pid = spawn({ "FX_LOCK" => LOCK.path }, RbConfig.ruby, "-e", HEAD + code, out: w, err: File::NULL, pgroup: true)
  w.close
  Thread.new do
    lines = [out.gets]
    sleep 0.3
    Process.kill(signal, -pid)
    if again
      sleep 0.3
      begin
        Process.kill(signal, -pid)
      rescue Errno::ESRCH, Errno::EPERM
        # the first one has ended the program
      end
    end
    killer = Thread.new { sleep 60; Process.kill(:KILL, -pid) }
    status = Process.wait2(pid).last
    killer.kill
    [lines.first, out.read, status.exitstatus, status.termsig]
  end
end

runs = CASES.flat_map { |name, code| [:INT, :TERM].map { |s| [name, s, start(code, s, false)] } }
# The program comes from stdin, a pipe that stays open: CRuby ends with the
# status 1 and no signal.
[:INT, :TERM].each do |s|
  r, feed = IO.pipe
  pid = spawn(RbConfig.ruby, "-", in: r, err: File::NULL)
  feed.write("# fill\n" * 200_000)   # returns when the command is reading
  Process.kill(s, pid)
  status = nil
  400.times { (status = Process.wait2(pid, Process::WNOHANG)&.last) ? break : sleep(0.05) }
  Process.kill(:KILL, pid) unless status
  p ["reading stdin", s, status&.exitstatus, status&.termsig]
end
runs << ["a second signal in a slow rescue", :INT,
         start("begin; caught { ready; sleep }; sleep 3; rescue Interrupt; puts 'again'; sleep 1.5; puts 'end'; end", :INT, true)]
runs << ["a second signal in a C call", :INT, start("ready; locked", :INT, true)]
runs.each { |name, signal, t| p [name, signal, *t.value] }
