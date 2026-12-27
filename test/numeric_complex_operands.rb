# A real number with a Complex, a Bignum with a Rational, and the exact
# quotients of fdiv: each pair answers as CRuby's numeric tower does.

def show(lab)
  r = yield
  puts "#{lab} #{r.inspect}"
rescue StandardError => e
  puts "#{lab} #{e.class}: #{e.message}"
end

i = 3
f = 2.5
big = 2**70
nbig = -(2**70)
r3 = 3r
rn = Rational(-1, 3)
c = Complex(1, 2)
d = Complex(3, 0)

# a Complex with Float parts to an Integer power, and a Bignum power
show("c05 ** 3") { Complex(0.5, 0.0) ** 3 }
show("cn ** -2") { Complex(-0.5, 0.0) ** -2 }
show("c ** big") { c ** big }
show("c ** nbig") { c ** nbig }
show("i ** big+1") { Complex(0, 1) ** (big + 1) }
show("c55 ** big+3") { Complex(0.5, 0.5) ** (big + 3) }
show("c15 ** big+1") { Complex(-1.5, 1.5) ** (big + 1) }
show("d ** big") { d ** big }
show("one ** nbig") { Complex(1, 0) ** nbig }
show("zero ** nbig") { Complex(0, 0) ** nbig }

# a real base with a Complex exponent
show("f ** c") { f ** c }
show("-f ** c") { (-f) ** c }
show("r3 ** c") { r3 ** c }
show("rn ** d") { rn ** d }

# % and divmod by a Complex
show("i % c") { i % c }
show("f % c") { f % c }
show("big % c") { big % c }
show("i.modulo(c)") { i.modulo(c) }
show("i.divmod(c)") { i.divmod(c) }
show("f.divmod(c)") { f.divmod(c) }
show("big.divmod(c)") { big.divmod(c) }
show("r3.divmod(c)") { r3.divmod(c) }
show("r3 % c") { r3 % c }

# a Bignum and a Complex compared
show("big == c") { big == c }
show("big != c") { big != c }
show("c == big") { c == big }

# a Bignum's identity
other = big
show("big.equal?(big)") { big.equal?(big) }
show("big.equal?(other)") { big.equal?(other) }
show("big.equal?(2**70)") { big.equal?(2**70) }
show("big.equal?(3)") { big.equal?(3) }

# a Bignum with a Rational
show("big + r3") { big + r3 }
show("big - rn") { big - rn }
show("big * rn") { big * rn }
show("big / rn") { big / rn }
show("big % rn") { big % rn }
show("rn - big") { rn - big }
show("rn / big") { rn / big }
show("rn % big") { rn % big }
show("r3 ** big") { r3 ** big }
show("big.divmod(r3)") { big.divmod(r3) }
show("nbig.divmod(rn)") { nbig.divmod(rn) }
show("r3.divmod(big)") { r3.divmod(big) }
show("rn.divmod(nbig)") { rn.divmod(nbig) }

# fdiv: the exact quotient rounded once
show("0.fdiv(rn)") { 0.fdiv(rn) }
show("10.fdiv(10/3r)") { 10.fdiv(Rational(10, 3)) }
show("7.fdiv(10/3r)") { 7.fdiv(Rational(10, 3)) }
show("r.fdiv(10)") { Rational(10, 3).fdiv(10) }
show("r.fdiv(-5/11r)") { Rational(10, 3).fdiv(Rational(-5, 11)) }
show("r3.fdiv(big)") { r3.fdiv(big) }
show("rn.fdiv(nbig)") { rn.fdiv(nbig) }
show("r3.fdiv(c)") { r3.fdiv(c) }
show("f.fdiv(c)") { f.fdiv(c) }
show("c.fdiv(rn)") { c.fdiv(rn) }
show("Complex(0, 2).fdiv(rn)") { Complex(0, 2).fdiv(rn) }

# <=> with a NaN or a Complex
nan = Float::NAN
inf = Float::INFINITY
show("r3 <=> nan") { r3 <=> nan }
show("rn <=> -0.0") { rn <=> -0.0 }
show("inf <=> d") { inf <=> d }
show("-inf <=> d") { -inf <=> d }
show("inf <=> c") { inf <=> c }
