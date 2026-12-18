# spinel: int64
# Bignum#div by a Float truncates the quotient in CRuby; a Bignum held in a
# value that may be nil divides as the typed one does.
b = 2**64
x = -b
x = nil if ARGV.size > 99
p x.div(2.0 * b)
p (-b).div(2.0 * b)
y = -3 * b
y = nil if ARGV.size > 99
p y.div(2.0 * b)
p y.div(0.3 * b)
z = b
z = nil if ARGV.size > 99
[2.5, -2.0 * b, Float::INFINITY, 0.0, Float::NAN, 1e-300].each do |f|
  begin
    p z.div(f)
  rescue ZeroDivisionError, FloatDomainError => e
    p e
  end
end
w = 7
w = nil if ARGV.size > 99
p w.div(-2.0)
v = [b, 1.5][0]
p v.div(-3.0 * b)
