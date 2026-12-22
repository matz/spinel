# A send by a run-time name with a literal block, on a class whose method_missing takes the name: a return in the
# block leaves the method the block is written in, and the block reads its parameter where the name is computed.
class Table
  def a = 1
  def take(n) = n
  def each_twice = [yield(1), yield(2)]
end
class Hook
  def method_missing(name, *args, &blk) = [name, args, blk&.call(9)]
  def respond_to_missing?(*) = true
end
class Yields
  def method_missing(name, *args) = [name, args, yield(7)]
  def respond_to_missing?(*) = true
end
ALL = [Table.new, Hook.new, Yields.new]
def ret(o, n)
  o.send(n) { |x| return [:ret, x] }
end
def ret_if(o, n)
  r = o.send(n) { |x| return :big if x > 8; x }
  [:after, r]
end
def ret_nested(o, n)
  o.public_send(n) { |x| [x, 2].each { |y| return [:inner, y] } }
end
def ret_arg(o, n)
  o.__send__(n, 5) { |x| return [:arg, x] }
end
def computed(o, n) = o.send(n.to_sym) { |x| x + 1 }
def computed_break(o, n) = o.send(n.to_sym) { |x| break [:broke, x] }
def computed_throw(o, n) = catch(:done) { o.send(n.to_sym) { |x| throw :done, [:thrown, x] } }
def computed_raise(o, n)
  o.send(n.to_sym) { |x| raise "got #{x}" }
rescue RuntimeError => e
  e.message
end
def pass(o, n, &blk) = o.send(n, &blk)
def through(o, n)
  pass(o, n) { |x| return [:through, x] }
end
ALL.each do |o|
  p ret(o, :a), ret(o, "a"), ret_if(o, :a), ret_nested(o, :a), ret_arg(o, :take)
  p computed(o, "a"), computed(o, "each_twice"), computed_break(o, "a"), computed_throw(o, "a"), computed_raise(o, "a")
  p through(o, :a), pass(o, :a) { |x| x * 2 }
end
