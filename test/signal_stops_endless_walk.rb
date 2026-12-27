# A signal ends a walk that collects for good, whichever loop of the runtime
# or of the compiled chain runs it: the pull of the walk's next value takes
# it. The generator's ensure runs, and later walks are whole.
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
n = 0
old = trap("USR1") { n += 1; throw :out if n == 2; Process.kill(:USR1, Process.pid) }
catch(:out) do
  Process.kill(:USR1, Process.pid)
  (1..).each_slice(2).to_a
end
trap("USR1", old)
p n
p g.first(2), (1..7).each_slice(3).to_a
