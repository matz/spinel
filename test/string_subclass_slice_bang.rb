# slice! and setbyte on a String subclass instance return String's value
class Buf < String
end

b = Buf.new("foo bar")
x = b.slice!(1)
p x, x.class, x.upcase
p b.slice!(0, 2)
p b.slice!(/a/)
p b.slice!("b")
p b.slice!(1..2)
p b.slice!(9)
p b.slice!(/z/)
p b, b.class

c = Buf.new("abc")
p c.setbyte(0, 65)
p c
p c.slice!(0).ord + 1

class Tail < Buf
  def last!
    slice!(-1)
  end
end
t = Tail.new("xyz")
p t.last!
p t.slice!(0)
p t, t.class

def cut(s) = s.slice!(0)
p cut(Buf.new("pq"))
p cut(+"rs")
