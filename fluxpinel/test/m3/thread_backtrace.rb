# Thread#backtrace and backtrace_locations, of another thread, the main
# one and the running one
q = Queue.new
def waits(q) = q.pop
t = Thread.new { [1].each { waits(q) } }
Thread.pass until q.num_waiting == 1
bt = t.backtrace.map { |l| l.sub(/.*thread_backtrace/, "thread_backtrace") }
p bt.first(5)
p t.backtrace_locations.map(&:lineno).last, t.backtrace_locations.first.class
p t.backtrace(1).size == bt.size - 1, t.backtrace(1, 1).size, t.backtrace(0..1).size, t.backtrace(99)
main = Thread.main
p Thread.new { main.backtrace.last[/:\d+:in.*/] }.value
def here = Thread.current.backtrace.map { |l| l[/in .*/] }
p here
q << 1
t.join
p t.backtrace, t.backtrace_locations

# a negative level or size
queue = Queue.new
waiting = Thread.new { queue.pop }
Thread.pass until queue.num_waiting == 1
[[-1], [0, -1], [0, -2], [-3, 1]].each do |args|
  %i[backtrace backtrace_locations].each do |m|
    waiting.send(m, *args)
  rescue ArgumentError => e
    p e.message
  end
end
p waiting.backtrace(0, 0), waiting.backtrace(0..-1).size == waiting.backtrace.size, waiting.backtrace(100)
queue << 1
waiting.join
