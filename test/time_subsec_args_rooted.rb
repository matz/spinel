# spinel: gc-stress
# A subsecond made by the call itself (a Rational, a boxed number) stays
# live while the Time it goes into is made.
def frac(i) = [Rational(1, 2), 2.5, 250][i]
p Time.mktime(2020, 1, 1, 0, 0, 0, Rational(1, 2)).nsec
p Time.local(2020, 1, 1, 0, 0, 0, frac(0)).nsec
p Time.gm(2020, 1, 1, 0, 0, 0, frac(1)).nsec
p Time.utc(2020, 1, 1, 0, 0, Rational(7, 2)).nsec
p Time.utc(2020, 1, 1, 0, 0, frac(0)).nsec
p Time.at(Rational(3, 2)).utc.nsec
p Time.at(1, Rational(1, 2)).nsec
p Time.at(1, frac(1), :millisecond).nsec
p Time.at(1, Rational(5, 2), :usec).nsec
p Time.at(frac(0)).nsec
p Time.new(2020, 1, 1, 0, 0, Rational(1, 4), "+00:00").nsec
p Time.new(2020, 1, 1, 0, 0, frac(0), "Z").nsec
p Time.new(2020, 1, 1, 0, 0, Rational(1, 4), in: "+09:00").nsec
p Time.utc(2020, 1, 1, 0, 0, 0, Rational(1, 2)).nsec
