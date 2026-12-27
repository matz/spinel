# A Method of [] or slice whose argument is a Range on some calls and an
# Integer on others: the wrapper took it as an Integer index.
def t; yield; rescue TypeError, NoMethodError, ArgumentError, NotImplementedError => e; puts "#{e.class}: #{e.message}"; end
def pk(i) = i.odd? ? (0..1) : 0
def pf(i) = i.odd? ? 1.0 : 1
b = [10, 20, 30]; s = "hello"; w = %w[a b c]; f = [1.5, 2.5]; m = [1, "a", nil]
sy = [:a, :b]
[1, 2].each { |i|
  t { p b.method(:[]).call(pk(i)) }
  t { p s.method(:[]).call(pk(i)) }
  t { p w.method(:[]).call(pk(i)) }
  t { p f.method(:[]).call(pk(i)) }
  t { p m.method(:[]).call(pk(i)) }
  t { p sy.method(:[]).call(pk(i)) }
  t { p b.method(:slice).call(pk(i)) }
  t { p b.method(:[]).call(pf(i)) }
  t { p b.method(:first).call(pf(i)) }
  g = b.method(:[])
  t { p g.call(pk(i)) }
  t { p g.(pk(i)) }
  t { p g[pk(i)] }
  t { p b.method(:at).call(pf(i)) }
  t { p b.method(:values_at).call(pk(i)) }
}
x = [0, 1..2, "h", nil]
x.each { |k| t { p s.method(:[]).call(k) } }
class Ar < Array; end
class St < String; end
[1, 2].each { |i|
  t { p Array.instance_method(:[]).bind_call(b, pk(i)) }
  t { p String.instance_method(:[]).bind(s).call(pk(i)) }
  t { p b.method(:[]).unbind.bind(b).call(pk(i)) }
  t { p Ar.new(b).method(:[]).call(pk(i)) }
  t { p St.new(s).method(:[]).call(pk(i)) }
  t { p [b.method(:[]), 1][0].call(pk(i)) }
  t { p s.method(:slice).call(pk(i)) }
  t { p s.method(:byteslice).call(pk(i)) }
  t { p b.dup.method(:slice!).call(pk(i)) }
  t { p s.dup.method(:slice!).call(pk(i)) }
  t { v = b.method(:[]).call(pk(i)); p v.is_a?(Array), v }
  t { h = { 0 => 5 }; p h.method(:[]).call(pk(i)) }
  t { p b.method(:[]).curry[pk(i)] }
  t { p (b.method(:[]) >> ->(z) { z.inspect }).call(pk(i)) }
  t { p b.public_method(:[]).call(pk(i)) }
}
p [0..1, 1].map(&b.method(:[]))
p [0..1, 1].map(&s.method(:[]))
p [0, "l", /l+/, 1..2, nil].map { |k| begin; s.method(:[]).call(k); rescue TypeError; :te; end }
