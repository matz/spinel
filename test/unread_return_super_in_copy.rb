# A method whose value nothing reads compiles as a void C function
# (Acc#note_it), also where the program has a `super` in a copy of a
# method's body a pass made: Flags#conv's super runs inside a block, and
# the copy of conv that takes its block as a proc (a proc form) hangs from
# no def. That super is conv's, as in the method it copies; it does not
# read every method of the program.
class Acc
  def initialize = (@n = [])
  def size = @n.size

  def note_it(x)
    @n << x if x > 0
  end
end

class Conv
  def conv(v)
    yield v
    v * 2
  end
end

class Flags < Conv
  def conv(v)
    if v.is_a?(Array)
      r = 0
      v.each { |s| r |= super(s) }
      r
    else
      super(v)
    end
  end
end

f = Flags.new
seen = []
p f.conv([1, 2]) { |x| seen << x }
p f.conv(5) { |x| seen << x * 10 }
p seen
a = Acc.new
a.note_it(3)
a.note_it(0)
p a.size
