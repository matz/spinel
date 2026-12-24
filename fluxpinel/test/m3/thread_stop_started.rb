# stop? and status of a thread that waits for its turn to run: it does not sleep
early = 0
40.times do
  started = false
  t = Thread.new { started = true; Thread.stop; :woke }
  Thread.pass until t.stop?
  early += 1 unless started
  p t.status unless t.status == "sleep"
  t.run
  p t.value unless t.value == :woke
end
p early

# a thread that a raise or a kill ended while it ran is not alive
ended = 8.times.map do
  t = Thread.new { x = 0; loop { x += 1 } }
  t.report_on_exception = false
  Thread.pass
  t.raise(ArgumentError)
  Thread.pass while t.alive?
  [t.status, t.stop?]
end
p ended.uniq
killed = 6.times.map { Thread.new { x = 0; loop { x += 1 } } }
Thread.pass
p killed.each(&:kill).each(&:join).map(&:stop?).uniq
# and one that stops in its ensure can be woken
running = false
t = Thread.new do
  running = true
  loop { }
ensure
  Thread.stop
end
t.report_on_exception = false
Thread.pass until running
t.raise(ArgumentError)
Thread.pass until t.stop?
p t.status
t.wakeup
Thread.pass while t.alive?
p t.status, t.stop?
