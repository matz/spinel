# inject and reduce handed a block held in a local or an instance variable: where
# it is nil, no block was given and the last argument is the operator.
def held(o, x, &b)
  t = b
  o.inject(x, &t)
end
p held([3, 1, 2], :+), held(1..3, :+), held([1, 2], 5) { |a, c| a * c }

def keys(o, x, **k, &b) = o.inject(x, **k, &b)
def seeded(o, x, **k, &b) = o.reduce(1, x, **k, &b)
p keys([3, 1, 2], :+), keys(1..3, :*), keys([1, 2], 5) { |a, c| a * c }
p seeded([3, 1, 2], :+), seeded(1..3, :*)

def bare(o, &b)
  t = b
  o.reduce(&t)
end
p bare([3, 1, 2]) { |a, c| a - c }
begin
  bare([1, 2])
rescue ArgumentError, LocalJumpError => e
  puts e.class
end

class Folder
  def initialize(&b) = @b = b
  def run(o, x) = o.inject(x, &@b)
end
p Folder.new.run([1, 2, 3], :+), Folder.new { |a, c| a - c }.run([1, 2, 3], 10)

class Proxy
  def initialize(&b) = @make = b
  def method_missing(n, *a, **k, &b) = @make.call.public_send(n, *a, **k, &b)
  def respond_to_missing?(n, all = false) = true
end
l = Proxy.new { [3, 1, 2] }
p l.inject(:+), l.sort, l.inject { |a, c| a * c }

# the receiver and the arguments run before the block is read
class Turns
  def initialize = @b = nil
  def on
    @b = proc { |a, c| a * c }
    [2, 3, 4]
  end
  def off
    @b = nil
    [2, 3, 4]
  end
  def seed(v, blk)
    @b = blk
    v
  end
  def started = on.inject(&@b)
  def stopped(x) = off.inject(x, &@b)
  def by_seed(v, blk) = [5, 6].inject(seed(v, blk), &@b)
end
t = Turns.new
p t.started, t.stopped(:+), t.by_seed(1, proc { |a, c| a + c * 2 }), t.by_seed(:*, nil)

# an argument that writes the receiver's local, or a seed's, as well as the
# block: the call keeps the values read ahead of it
class Order
  def recv
    @b = proc { |x, y| x + y }
    a = [1, 2]
    a.inject((a = [9]; @b = proc { |x, y| x + y }; 0), &@b)
  end

  def five
    @b = nil
    (r = [1, 2]; x = (@b = proc { |u, v| u * 10 + v }); y = 0; z = 0; w = 0; r).inject(&@b)
  end

  # `&.` on nil runs no argument
  def safe(r)
    @b = proc { |x, y| x + y }
    v = r&.inject((puts "argument"; @b = proc { |x, y| x * y }; 5), &@b)
    p v, @b.call(3, 4)
  end
end
p Order.new.recv, Order.new.five
Order.new.safe([1, 2])
Order.new.safe(nil)
