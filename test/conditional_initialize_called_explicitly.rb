# A def of initialize a run-time condition decides, in a class whose method calls initialize(x) itself: the call
# runs that initialize and answers its value.
class R
  def initialize(s) = (@s = s) if ARGV.size < 100
  def reload(s)
    initialize(s)
    self
  end
  def s = @s
end
p R.new(1).reload(2).s

class Q
  if !ARGV.any? then def initialize(s) = (@s = s) else :sym end
  def reload(s)
    v = initialize(s)
    [v, self]
  end
  def s = @s
end
v, q = Q.new(1).reload(3)
p v, q.s

class U
  unless ARGV.size > 5
    def initialize(a, b = 2)
      @a = a + b
    end
  end
  def again(x) = initialize(x)
  def a = @a
end
u = U.new(1)
p u.a
p u.again(10)
p u.a
class W
  if ARGV.size > 5
    def initialize(s) = (@s = s)
  else
    def initialize(s) = (@s = -s)
  end
  def reload(s) = initialize(s)
  def s = @s
end
w = W.new(1)
p w.s, w.reload(4), w.s
