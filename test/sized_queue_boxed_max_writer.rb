# SizedQueue#max= on a boxed SizedQueue (one read out of an Array) sets the
# size and returns the value; a larger size lets a parked pusher go on. A
# boxed plain Queue raises NoMethodError with the receiver and the arguments,
# a size below 1 ArgumentError and a String TypeError. A splat is expanded.
def wait_until
  500.times { break if yield; sleep 0.01 }
end

qs = [SizedQueue.new(1), Queue.new, 1]
sq = qs[0]
p(sq.max = 3)
p sq.max
p sq.send(:max=, 4), sq.max

full = [SizedQueue.new(1), 1][0]
full.push(:a)
pusher = Thread.new { full.push(:b); :pushed }
wait_until { full.num_waiting == 1 }
full.max = 2
p pusher.join(5)&.value
p full.size, full.max

begin
  qs[1].max = 2
rescue NoMethodError => e
  puts "NoMethodError: #{e.message}"
  p [e.receiver.equal?(qs[1]), e.args, e.name]
end
[0, "x"].each do |v|
  sq.max = v
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end
sq.max = 2.7
p sq.max
begin
  qs[2].max = 1
rescue NoMethodError => e
  puts "NoMethodError: #{e.message}"
end

sizes = [5]
p sq.send(:max=, *sizes), sq.max
size = 6
p sq.send(:max=, *size), sq.max
nothing = nil
begin
  sq.send(:max=, *nothing)
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
end
sq.max = 5
[[], [1, 2]].each do |a|
  sq.send(:max=, *a)
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
end
begin
  sq.send(:max=, 3, 4)
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
end
begin
  qs[1].send(:max=, *[6, 7])
rescue NoMethodError => e
  p e.args
end
p sq.max
