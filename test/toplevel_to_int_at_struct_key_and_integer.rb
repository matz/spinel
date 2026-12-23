class Bar; end
class Baz
  def initialize(n) = @n = n
  def to_int = @n
end
def to_int = 7
def to_str = "s"

def t
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

b = Bar.new
t { [b].pack("C") }
t { [b].pack("a") }
t { [b].pack("U") }

S = Struct.new(:x, :y)
s = S.new(1, 2)
t { s[b] }
t { s[b] = 5 }
t { s.dig(b) }
t { s[Baz.new(1)] }
t { s[Baz.new(-2)] }
t { s[Baz.new(5)] }
t { s[Baz.new(0)] = 9; s }
t { s.dig(Baz.new(1)) }
t { s[Object.new] }
t { s[[1]] }
t { s[true] }
t { s[nil] }
t { s[1.9] }

t { Integer(b) }
t { Integer(self) }
t { Integer(:sym) }
t { Integer([1]) }
t { Integer({a: 1}) }
t { Integer(1..2) }
t { Integer(true) }
t { Integer(nil) }
t { Integer(Object.new) }
t { Integer(:sym, exception: false) }
t { Integer([1], exception: false) }
t { Integer(nil, exception: false) }
t { Integer(b, exception: false) }
[:a, 1, [2]].each { |v| t { Integer(v) } }
