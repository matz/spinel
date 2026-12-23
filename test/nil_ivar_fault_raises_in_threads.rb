# spinel: gc-stress
# A release build turns a fault through a nil ivar into NoMethodError in
# every thread, while the others park on a Queue, a Mutex and a
# ConditionVariable, wake, allocate and collect around it: each thread
# rescues its own, and the runtime's locks they take and release in
# between never let a fault under one of them be raised.
class Point
  attr_accessor :x
  def initialize(x) = (@x = x)
end

class Holder
  def fill(x) = (@pt = Point.new(x))
  def clear = (@pt = nil)
  def read = @pt.x
  def write(v) = (@pt.x = v)
end

q = Queue.new
done = Queue.new
mu = Mutex.new
cv = ConditionVariable.new
shared = []
turn = 0

threads = 6.times.map do |i|
  Thread.new do
    h = Holder.new
    rescued = 0
    sum = 0
    40.times do |k|
      q.pop
      mu.synchronize do
        cv.wait(mu) while turn % 6 != i
        turn += 1
        cv.broadcast
      end
      begin
        sum += h.read
      rescue NoMethodError
        rescued += 1
      end
      begin
        h.write(k)
      rescue NoMethodError
        rescued += 1
      end
      h.fill(k)
      sum += h.read
      h.clear
      mu.synchronize { shared << "t#{i}-#{k}" } if k % 10 == 0
      GC.start if k % 13 == 0
      Thread.pass
    end
    done << [i, rescued, sum]
  end
end

(6 * 40).times { q << :go }
results = 6.times.map { done.pop }.sort
threads.each(&:join)
results.each { |i, r, s| puts "thread #{i}: rescued #{r}, sum #{s}" }
puts shared.size
puts turn
