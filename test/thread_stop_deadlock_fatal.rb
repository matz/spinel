# Thread.stop with no other thread left that could wake main is CRuby's
# deadlock: the fatal "No live threads left. Deadlock?", which
# `rescue Exception` catches. It hung, counted as a timed sleep that some
# thread might still end. A thread that can still wake main is waited for.
waker = Thread.new do
  Thread.pass until Thread.main.stop?
  Thread.main.wakeup
end
Thread.stop
p :woken
waker.join

sleeper = Thread.new { sleep 0.05 }
Thread.new do
  sleeper.join
  Thread.pass until Thread.main.stop?
  Thread.main.wakeup
end
Thread.stop
p :woken_after_sleep

begin
  Thread.new { Thread.stop }
  Thread.stop
  p :ng
rescue Exception => e
  p [e.class, e.message.lines.first.chomp]
end
