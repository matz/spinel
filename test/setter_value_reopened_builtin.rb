# spinel: int64
# An assignment `x.v = e` through a writer that a reopened builtin defines is
# worth e, whatever the writer returns, and so is `x&.v = e`.
class Numeric
  def zz=(v)
    [5, v]
  end
end

class Object
  def tag=(v)
    [:tag, v]
  end
end

module Noted
  def note=(v)
    print "note "
    true
  end
end

class String
  include Noted

  def zz=(v)
    @zz = v
    nil
  end

  def zz = @zz
end

def three = (print "recv "; 3)
def nine = (print "value "; 9)
def maybe(x) = (print "maybe "; x)

i = 3
p(i.zz = 7)
p(i&.zz = 8)
p(2.5.zz = 1, (1r.zz = 2), ((2**70).zz = 3))
p(three.zz = nine)
p(three&.zz = nine)
p(maybe(nil)&.zz = nine)
p(maybe(4)&.zz = nine)
p((i.zz = nil), (i&.zz = false))
a = b = (i.zz = [1, 2])
p a, b
p [i.zz = 1, 2], { k: (i&.zz = 2) }, "#{i.zz = 3}"

p((:a.tag = 1), (nil.tag = 2), ((1..2).tag = 3), ({}.tag = 4), ([1].tag = 5), (RuntimeError.new("x").tag = 6))

s = +"s"
p(s.zz = 4)
p(s&.zz = 5)
p s.zz
p(s.note = :n)
t = +"t"
p(s.zz = t.zz = 6)
p s.zz, t.zz
p(s.zz += 1)

def through(x) = x.zz = 8
p through(2**70), through(3), through(+"q")
begin
  through(:sym)
rescue NoMethodError => e
  puts e.message
end

def last(x)
  return x&.zz = 4
end
p last(+"a"), last(nil)
i.zz = 1
s&.note = 2
puts
