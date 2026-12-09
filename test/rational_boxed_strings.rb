# Rational reads a String strictly where only the run time knows it is one
x = ["x", 1][0]
y = ["1/3", 1][0]
begin; p Rational(x, 2); rescue ArgumentError; puts $!.message; end
begin; p Rational("x", 2); rescue ArgumentError; puts $!.message; end
begin; p Rational(1, x); rescue ArgumentError; puts $!.message; end
begin; p Rational(1, "x"); rescue ArgumentError; puts $!.message; end
p Rational(y, 2), Rational("1/3", 2), Rational(2, "1/3")
begin; p Rational(x); rescue ArgumentError; puts $!.message; end
