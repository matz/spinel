# setbyte writes the low byte of its value, a Bignum's too, and answers the
# value it was given; the value is converted ahead of the index check.
def t = (yield rescue [$!.class, $!.message])
def box(v) = [v, 1, nil][0]

s = +"0123"
p s.setbyte(1, 2**70), s
p s.setbyte(2, 2**70 + 65), s
p s.setbyte(0, -2**70 + 66), s
p s.setbyte(3, box(2**80 + 67)), s
p s.setbyte(-1, box(68)), s
n = 2**64 + 300
p s.setbyte(1, n) == n, s

b = box(+"abc")
p b.setbyte(0, 2**70 + 66), b
p b.setbyte(1, box(2**70 + 67)), b

p t { s.setbyte(1, 65.9) }, s
p t { s.setbyte(9, 2**70) }, t { s.setbyte(2**70, 1) }
p t { s.setbyte(1, nil) }, t { s.setbyte(1, "x") }, t { s.setbyte(9, nil) }
p t { "abc".freeze.setbyte(0, 2**70) }, t { "abc".freeze.setbyte(9, 2**70) }, t { "abc".freeze.setbyte(0, nil) }
p s

class Num
  def to_int = 70
end
o = Num.new
p s.setbyte(2, o).equal?(o), s

def put(s, v) = s.setbyte(0, v)
p put(s, 65), put(s, 2**80 + 72), s
x = s.setbyte(1, 73) + 1
y = s.setbyte(2, box(74)) + 1
p x, y, s, s.send(:setbyte, 0, 2**70 + 75), s
4.times { |i| s.setbyte(i, box(i * 300)) }
p s
