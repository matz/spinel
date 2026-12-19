# A push or a concat ending a block whose value the call throws away keeps
# its receiver an Array of one class: builtin walks (each_with_index and
# each.with_index run through copies of their definitions, each_index),
# Mutex#synchronize inside one, a Thread whose value no call reads, a
# method of the program's whose yields drop their values, Kernel#loop,
# step, zip and String#scan with a block, and a walk on a parameter typed
# only in a later round (boxed for a round, its array's each_with_index
# went through the Enumerable copy). (Each Array is
# read on its own: one boxed would box the others through a shared reader.)
class W
  def initialize(v)
    @v = v
  end
  attr_reader :v
end

class Bag
  def initialize
    @l = [1, 2]
  end

  def each_item
    @l.each { |x| yield x }
    nil
  end
end

ta = [W.new(1)]
[1, 2].each_with_index { |x, i| ta.push(W.new(x + i)) }
tb = [W.new(1)]
[1, 2].each.with_index { |x, i| tb.push(W.new(x * i)) if i > 0 }
tc = [W.new(1)]
[1, 2].each_index { |i| tc.concat([W.new(i)]) }
m = Mutex.new
td = [W.new(1)]
[3, 4].each { |x| m.synchronize { td.push(W.new(x)) } }
te = [W.new(1)]
t = Thread.new { m.synchronize { te.push(W.new(5)) } }
t.join
tf = [W.new(1)]
Bag.new.each_item { |x| tf.push(W.new(x)) }
tg = [W.new(1)]
i = 0
loop do
  i += 1
  break if i > 3
  tg << W.new(i)
end
th = [W.new(1)]
1.step(5, 2) { |x| th << W.new(x) }
ti = [W.new(1)]
[1, 2].zip([3, 4]) { |x, y| ti << W.new(x + y) }
tj = [W.new(1)]
"a b".scan(/\w/) { |x| tj << W.new(x.size) }

def fill(k)
  tk = []
  k.times { |x| tk << W.new(x) }
  last = -1
  tk.each_with_index { |w, x| last = x; break if w.v == 1 }
  [last, tk.sum(&:v)]
end

p ta.sum(&:v), tb.sum(&:v), tc.sum(&:v), td.sum(&:v), te.sum(&:v), tf.sum(&:v)
p tg.sum(&:v), th.sum(&:v), ti.sum(&:v), tj.sum(&:v), fill(4)
