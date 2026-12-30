require_relative "numparts"
p NumParts.fraction(Rational(6, -8))
p NumParts.fraction(Rational(18_446_744_073_709_551_616, 3))
p NumParts.fraction(Rational(1, 18_446_744_073_709_551_616))
p NumParts.parts(Complex(1, 2.5))
p NumParts.parts(Complex(Rational(1, 3), -4))
