# signal_stops_endless_walk in a program with a thread, whose signals go by way of the safe points
Thread.new { sleep }
def ended_by_term
  pid = Process.pid
  k = nil
  begin
    k = Process.spawn("sh", "-c", "sleep 0.1; kill -TERM #{pid}")
    yield
    puts "not reached"
  rescue SignalException => e
    puts "#{e.class} #{e.message}"
  end
  Process.wait(k)
end
ended_by_term { (1..).each_slice(2).map { |x| x[0] }.size }
ended_by_term { (1..).each_entry.to_a.size }
ended_by_term { [1, 2].cycle.each_cons(2).count }
ended_by_term { (1..).lazy.select { |x| x < 0 }.first(1) }
ended_by_term { [1, 2].cycle.lazy.select { |x| x < 0 }.first(1) }
ended_by_term { (1..).slice_when { |a, b| false }.first(1) }
g = Enumerator.new do |y|
  loop { y << 1 }
ensure
  puts "generator's ensure"
end
ended_by_term { g.each_slice(2).to_a }
p g.first(2), (1..7).each_slice(3).to_a
