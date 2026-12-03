# Kernel#Rational with a String beside a number parses the String, rather
# than reading its address as the numerator or denominator.
p Rational("1", 3)
p Rational(1, "3")
p Rational("0.5", 2)
s = "1"
p Rational(s, 3)
p Rational(3, s)
p Rational("1", 10**30)
p Rational(10**30, "7")
p Rational("1", 1.5)
p Rational("1/3", Rational(1,2))
t = String.new("2")
p Rational(t, 6)
begin; Rational("x", 3); rescue => e; p [e.class, e.message]; end
begin; Rational("1", 0); rescue => e; p [e.class, e.message]; end
begin; Rational("1", nil); rescue => e; p [e.class, e.message]; end
begin; Rational("1", "0"); rescue => e; p [e.class, e.message]; end
u = [1, "2"][ARGV.size]
p Rational(u, "4")
p Rational("4", u)
