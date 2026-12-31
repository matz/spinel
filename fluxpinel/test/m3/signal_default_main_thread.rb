def check(sig)
  q = Queue.new
  sender = Thread.new do
    sleep 0.05
    Process.kill(sig, Process.pid)
    sleep 2
    q << :timeout
  end
  begin
    yield sender, q
    puts "wait returned"
  rescue SignalException => e
    p [e.class, e.message, Thread.current == Thread.main, sender.alive?]
  ensure
    sender.kill.join
  end
end

check(:TERM) { |t, _| t.join }
check(:INT) { |t, _| t.value }
check(:TERM) { |_, q| q.pop }
check(:INT) { sleep 2 }
