# A default SIGTERM or SIGINT ends a loop of main's own that allocates nothing, in a program with threads:
# before the first one starts, beside one that sleeps, and in the wait for one that loops
def ended_by(sig)
  k = nil
  begin
    k = Process.spawn("sh", "-c", "sleep 0.1; kill -#{sig} #{Process.pid}")
    yield
    puts "not reached"
  rescue SignalException => e
    puts "#{e.class} #{e.signo}"
  end
  Process.wait(k)
end

def spin
  i = 0
  while true
    i += 1
    i = 0 if i > 1000
  end
ensure
  puts "ensure"
end

ended_by(:TERM) { spin }
ended_by(:INT) { spin }
Thread.new { sleep }
ended_by(:TERM) { spin }
ended_by(:INT) { spin }
ended_by(:TERM) { (1..).lazy.select { |x| x < 0 }.first(1) }
t = Thread.new { i = 0; i = (i + 1) & 1023 while true }
ended_by(:TERM) { t.join }
ended_by(:INT) { spin }
t.kill
t.join
puts "done"
