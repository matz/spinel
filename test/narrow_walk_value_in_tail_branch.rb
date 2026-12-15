# An Array of objects is a typed array (State#@roots) when no walk over
# it hands the array on: Sampler#dump! ends in `roots.each`, so its value
# is the array, but its only call is `dump!(state) unless @off`, the value
# of record_draw, which nothing reads. The `super` into a yielding method
# (Flags#conv) puts nodes of the program in two methods at once, which
# sends the question to the whole-program answer: that answer took a call
# in a branch at a method's end as read whether or not the method was.
class Conv
  def conv(v)
    yield v
    v * 2
  end
end

class Flags < Conv
  def conv(v)
    super(v)
  end
end

class Node
  def initialize(v) = (@v = v)
  def v = @v
end

class State
  def initialize = (@roots = [Node.new(1), Node.new(2)])
  def roots = @roots
end

class Sampler
  def initialize(off)
    @n = 0
    @off = off
  end

  def n = @n

  def record_draw(state)
    @n += 1
    dump!(state) unless @off
  end

  def dump!(state)
    state.roots.each do |r|
      @n += r.v
    end
  end
end

p Flags.new.conv(3) { |x| x + 1 }
st = State.new
s = Sampler.new(false)
3.times { s.record_draw(st) }
p s.n
q = Sampler.new(true)
q.record_draw(st)
p q.n
p st.roots.map(&:v).sum
