# spinel: int64
# A Rational's own to_int below a call that may meet it, what Integer() does where to_int gives no Integer, and a
# to_int that gives a Bignum.
def ask(a, x) = [a.first(7r/2), a[x], "ab" * x, 5 << x, 5[x]]
a = [5, 6, 7, 8]
2.times do |i|
  p ask(a, 7r/2), ask(a, [7r/2, 1][0]), Integer(7r/2)
  if i == 0
    class Rational; def to_int = 1; end
  end
end

class Complex
  def to_int = $answer
end
[4, nil, "9", 2r].each do |v|
  $answer = v
  p Integer(Complex(3, 0)), Integer([Complex(3, 0), "q"][0]), Integer(Complex(3, 0), exception: false)
end
begin
  a.first(Complex(3, 0))
rescue TypeError => e
  puts e.message
end

class Rational
  def to_int = 2**70
end
x = [7r/2, 1][0]
p 5[7r/2], 5[x], 5[7r/2, 1], 5[x, 1], 5 >> (7r/2), 5 >> x, (2**70) >> x
p 5.allbits?(7r/2), (2**71).allbits?(x), (2**70).anybits?(7r/2), Integer.sqrt(x), rand(7r/2).class, rand(x).class
[-> { a.first(7r/2) }, -> { a[x] }].each do |f|
  f.call
rescue RangeError => e
  puts e.message
end
