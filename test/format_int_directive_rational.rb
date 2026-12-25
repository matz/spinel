# format's Integer directives and %c take a Rational as Integer() takes it,
# truncated, typed or boxed.
p format("%d", Rational(3, 4)), format("%+5d", Rational(-7, 2)), format("%x", Rational(31, 2))
p format("%08.3b", Rational(5, 1)), format("%o", [Rational(9, 1), 1][0])
p format("%c", Rational(65, 1)), format("%c", Rational(3, 4))
p format("%d", Complex(4, 0))
p((format("%d", Complex(1, 2)) rescue $!.class))
