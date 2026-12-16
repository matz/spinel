# A Queue, SizedQueue, Mutex or ConditionVariable held boxed answers
# Object#to_s, its inspect, as CRuby's does.
q = Queue.new
sq = SizedQueue.new(2)
m = Mutex.new
cv = ConditionVariable.new
xs = [1, q, sq, m, cv][1..]
xs.each do |x|
  s = x.to_s
  p s.sub(/0x\h+/, "X"), s == x.inspect, "#{x}".sub(/0x\h+/, "X")
end
n = ("to_" + "s").to_sym
xs.each { |x| p x.send(n).sub(/0x\h+/, "X") }
