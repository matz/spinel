# A call of a method whose C function answers nothing, with a block that may
# break out of it, as a statement inside another block.
class Pool
  def initialize
    @queue = Queue.new
    @w = Thread.new { loop { if j = @queue.pop then j.call else break end } }
  end
  def post(&b) = @queue << b
  def wait = (@queue.close; @w.join)
end
out = Queue.new
pool = Pool.new
3.times { |i| pool.post { (break StandardError.new("e")) if ARGV.size > 99; out << i } }
pool.wait
p out.size
class Sink
  def initialize = @n = []
  def add(&b) = @n << b
  def size = @n.size
end
s = Sink.new
2.times { |i| s.add { break 9 if i > 5; i } }
p s.size
