require "tmpdir"

# A require of a file that another thread runs waits for it: then false, or
# the file runs again for the waiter where the first run did not finish.
# A file of this test stops at gate("name") until the test lets it go.
# (Two threads can both ask for a queue that is not there yet: one is made.)
$making = Mutex.new
queue = ->(h, k) { $making.synchronize { h.fetch(k) { h[k] = Thread::Queue.new } } }
$in = Hash.new(&queue)
$out = Hash.new(&queue)
$runs = Hash.new(0)
def gate(name)
  $in[name] << true
  $out[name].pop
end
def open_gate(name) = $out[name] << true
def asleep(thread)
  Thread.pass while thread.status == "run"
  thread
end
def t
  p yield
rescue Exception => e
  puts "#{e.class}: #{e.message.lines.first}"
end
def quiet(&block)
  Thread.new do
    Thread.current.report_on_exception = false
    block.call
  end
end

Dir.mktmpdir do |dir|
  dir = File.realpath(dir)
  $LOAD_PATH.unshift(dir)
  file = ->(name, body) { File.write("#{dir}/#{name}.rb", body) }
  run = ->(name, rest) { file.(name, "$runs[:#{name}] += 1\ngate(:#{name}) if $runs[:#{name}] == 1\n#{rest}") }

  run.("rw_ok", "module RwOk; end\n")
  a = Thread.new { require "rw_ok" }
  $in[:rw_ok].pop
  b = asleep(Thread.new { [require("rw_ok"), defined?(RwOk)] })
  c = asleep(Thread.new { require "#{dir}/rw_ok" })
  p [b.status, c.status]
  open_gate(:rw_ok)
  p a.value, b.value, c.value, $runs[:rw_ok]

  # the file raises: the waiter runs it
  run.("rw_raise", "raise 'first' if $runs[:rw_raise] == 1\n")
  a = quiet { require "rw_raise" }
  $in[:rw_raise].pop
  b = asleep(Thread.new { require "rw_raise" })
  open_gate(:rw_raise)
  t { a.value }
  p b.value, $runs[:rw_raise]

  # Thread#kill, Thread#raise and Thread#exit end the loading thread
  {
    rw_kill: ->(th) { th.kill },
    rw_interrupt: ->(th) { th.raise(RuntimeError, "interrupt") },
    rw_exit: ->(_) { open_gate(:rw_exit) },
  }.each do |name, stop|
    run.(name.to_s, name == :rw_exit ? "Thread.current.exit if $runs[:rw_exit] == 1\n" : "")
    a = quiet { require name.to_s; :not_stopped }
    $in[name].pop
    b = asleep(Thread.new { require name.to_s })
    stop.(a)
    t { a.value }
    p b.value, $runs[name]
  end

  # Thread#kill and Thread#raise end a waiting thread, and no other
  run.("rw_waiter", "")
  a = Thread.new { require "rw_waiter" }
  $in[:rw_waiter].pop
  b = asleep(Thread.new { require "rw_waiter"; :not_stopped })
  c = asleep(quiet { require "rw_waiter"; :not_stopped })
  d = asleep(Thread.new { require "rw_waiter" })
  b.kill
  c.raise(RuntimeError, "interrupt")
  p b.value
  t { c.value }
  p d.status
  open_gate(:rw_waiter)
  p a.value, d.value, $runs[:rw_waiter]

  # load runs the file, whatever a require does
  run.("rw_load", "")
  a = Thread.new { require "rw_load" }
  $in[:rw_load].pop
  p load("#{dir}/rw_load.rb"), $runs[:rw_load]
  open_gate(:rw_load)
  p a.value

  # a file that requires itself
  file.("rw_self", "p require('rw_self')\n$runs[:rw_self] += 1\n")
  p require("rw_self"), $runs[:rw_self]

  # another fiber of the loading thread cannot wait for it
  run.("rw_fiber", "")
  file.("rw_fibers", "t { Fiber.new { require 'rw_fibers' }.resume }\n")
  p require("rw_fibers")
  file.("rw_yield", "Fiber.yield :in_file\n$runs[:rw_yield] += 1\n")
  f = Fiber.new { require "rw_yield" }
  p f.resume
  t { require "rw_yield" }
  p f.resume, require("rw_yield"), $runs[:rw_yield]

  # two threads that require each other's files: a waits for main's before
  # main goes on to a's, and runs that file again once main has printed
  run.("rw_one", "$past_gate = true\np require('rw_two')\n")
  run.("rw_two", "gate(:rw_told) if $runs[:rw_two] == 2\np require('rw_one')\n")
  a = Thread.new { require "rw_one" }
  $in[:rw_one].pop
  b = Thread.new do
    $in[:rw_two].pop
    open_gate(:rw_one)
  end
  c = Thread.new do
    Thread.pass until $past_gate
    asleep(a)
    open_gate(:rw_two)
  end
  begin
    p require("rw_two")
  rescue Exception => e
    puts e.message.lines.first.chomp
  end
  open_gate(:rw_told)
  p a.value, $runs[:rw_one] + $runs[:rw_two] > 1

  # the loading thread joins a thread that waits for it, which cannot finish
  file.("rw_join", "$rw_waiter = asleep(Thread.new { require 'rw_join' })\np $rw_waiter.join(0.05)\n")
  p require("rw_join"), $rw_waiter.value

  # a trap proc cannot wait on a loading file, and leaves trap depth intact
  file.("rw_trap_fiber", "Fiber.yield :trap_mid\n$runs[:rw_trap_fiber] += 1\n")
  f = Fiber.new { require "rw_trap_fiber" }
  p f.resume
  trap_res = nil
  trap_done = false
  Signal.trap("USR1") do
    begin
      require "rw_trap_fiber"
      trap_res = :ok
    rescue Exception => e
      trap_res = [e.class, e.message]
    ensure
      trap_done = true
    end
  end
  Process.kill("USR1", Process.pid)
  sleep 0.005 until trap_done
  Signal.trap("USR1", "DEFAULT")
  p trap_res
  m = Mutex.new
  m.synchronize { p :after_trap_fiber_mutex }
  p f.resume, $runs[:rw_trap_fiber]

  run.("rw_trap_thread", "")
  a = Thread.new { require "rw_trap_thread" }
  $in[:rw_trap_thread].pop
  trap_res = nil
  trap_done = false
  Signal.trap("USR1") do
    begin
      require "rw_trap_thread"
      trap_res = :ok
    rescue Exception => e
      trap_res = [e.class, e.message]
    ensure
      trap_done = true
    end
  end
  Process.kill("USR1", Process.pid)
  sleep 0.005 until trap_done
  Signal.trap("USR1", "DEFAULT")
  open_gate(:rw_trap_thread)
  p trap_res, a.value
  m.synchronize { p :after_trap_thread_mutex }
end
