# Kernel#Rational of an empty Array or Hash literal, whose type carries no
# element type: CRuby's TypeError, or nil under exception: false, not the
# container's address read as an integer.
p((Rational({}) rescue $!))
p((Rational([]) rescue $!))
p((Rational(Hash.new) rescue $!))
p((Rational(Array.new) rescue $!))
p((Rational(([])) rescue $!))
p((Rational({}, 2) rescue $!))
p((Rational(1, []) rescue $!))
p Rational({}, exception: false)
p Rational([], exception: false)
p Rational(Hash.new, exception: false)
p Rational(3, exception: false)
