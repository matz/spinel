require_relative "blockdata"
p BlockData.walk(%w[first second third])
p BlockData.walk([])
class Guarded
  include Enumerable
  def initialize(list) = @list = list
  def each
    @list.each { yield _1 }
  ensure
    GC.start
  end
end
p BlockData.broken(%w[first second])
p BlockData.broken(Guarded.new(%w[third fourth]))
p BlockData.nested(%w[fifth sixth])
p BlockData.through(%w[seventh eighth])
# a proc called after its method returned, outside a C method and inside one
block = BlockData.lasting
block.call("ninth" + "")
GC.start
p BlockData.replay(block, "tenth" + ""), BlockData.replay(block, "eleventh" + "")
# an iterated method that yields from a Fiber
class Fibered
  include Enumerable
  def initialize(list) = @list = list
  def each
    Fiber.new { @list.each { yield _1 } }.resume
  end
end
p BlockData.pause(Fibered.new(%w[twelfth thirteenth])) { GC.start }
# a callback left by raise, throw and break, and one never come back to
200.times do |i|
  BlockData.pause(["a#{i}"]) { raise "out" }
rescue RuntimeError
end
p catch(:out) { BlockData.pause(%w[b]) { throw :out, 1 } }
p BlockData.pause(%w[c]) { break 2 }
fiber = Fiber.new { BlockData.pause(%w[d]) { Fiber.yield 3 } }
p fiber.resume
fiber = nil
GC.start
thread = Thread.new { BlockData.pause(%w[e]) { sleep } }
sleep 0.05 until thread.status == "sleep"
thread.kill
thread.join
GC.start
p BlockData.pause(%w[fourteenth]) { BlockData.pause(%w[inner]) { GC.start } }
# the kept proc from two Fibers and two Threads that overlap, and from a
# nested C method
first = Fiber.new { BlockData.overlap(block, "x1" + "") { Fiber.yield } }
second = Fiber.new { BlockData.overlap(block, "y1" + "") { Fiber.yield } }
first.resume
second.resume
p first.resume, second.resume
steps = [Queue.new, Queue.new]
threads = %w[x2 y2].zip(steps).map do |item, step|
  thread = Thread.new { BlockData.overlap(block, item + "") { step.pop } }
  sleep 0.05 until thread.status == "sleep"
  thread
end
steps.zip(threads).each do |step, thread|
  step << 1
  p thread.value
end
p BlockData.under(block, "z1" + "")
# the kept proc on a Fiber or a Thread of its own, which has no call of C
p BlockData.replay(->(x) { Fiber.new { block.call(x) }.resume; x }, "w1" + "")
p BlockData.replay(->(x) { Thread.new { block.call(x) }.join; x }, "w2" + "")
