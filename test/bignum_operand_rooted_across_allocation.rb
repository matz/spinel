# An Integer operation with a Bignum operand whose evaluation allocates:
# the Bignum one side makes (or the other side's promotion) stays rooted
# while the other side runs, whatever order C evaluates them in.
i = 3
p(i + (Object.new; 2**64))
p(i - (Object.new; 2**64))
j = 1
p(j * (Object.new; 2**63))
p((Object.new; 2**64) + i)
p((Object.new; 2**64) - (Object.new; 2**63))
p(i & (Object.new; 2**64 + 5))
p(i / (Object.new; 2**64))

b = 2**64
p 1.div((Object.new; b))
p 6.gcd((Object.new; b))
p 6.lcm((Object.new; b))
p 6 % (Object.new; b)
p 6.pow(2, (Object.new; b))
p 7.divmod((Object.new; b))
p 1.fdiv((Object.new; b))
p(i <=> (Object.new; b))

x = 2**64
p Rational(1, (Object.new; x))
p Rational((Object.new; x), 3)
p Rational((Object.new; x))

p (Object.new; 1).coerce(2.5)
p (Object.new; 1.0).coerce(1)
p (Object.new; 1.0).coerce(2.5)
p 6.coerce((Object.new; b))
p 1.coerce((Object.new; "2"))
