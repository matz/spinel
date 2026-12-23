# Thread.stop: the thread sleeps until run or wakeup
begin; Thread.stop; rescue ThreadError => e; p e.message; end
t = Thread.new { Thread.stop; :woke }
Thread.pass until t.stop?
p t.status, t.run.equal?(t), t.value
t = Thread.new { Thread.stop; 2 }
Thread.pass until t.stop?
t.wakeup
p t.value
