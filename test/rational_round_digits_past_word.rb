# spinel: int64
# Rational#round / #floor / #ceil / #truncate with a digit count whose power
# of ten passes the machine word answer the value when it fits: the scaled
# intermediate (1/3 over 10**20) is no small Rational, and raised RangeError
r = Rational(1, 3)
p r.truncate(-20)
p r.round(-20)
p r.floor(-20)
p((-r).ceil(-20))
p r.floor(-1000)
p Rational(4 * 10**18, 1).round(-19)
p Rational(5 * 10**18, 1).round(-19, half: :even)
p Rational(5 * 10**18, 1).round(-19, half: :down)
p Rational(1, 10**18).round(-1)
p Rational(1, 2).round(20)
p Rational(-3, 8).floor(30)
p Rational(1, 2).ceil(1000)
p Rational(1, 10**18 + 1).round(20)
n = -20
p r.truncate(n)
a = [r, 1]
p a[0].round(-20)
p a[0].floor(n)
p Rational(7, 3).round(2)
p Rational(-7, 3).floor(-1)
