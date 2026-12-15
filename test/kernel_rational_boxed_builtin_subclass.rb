# Kernel#Rational of a boxed value: an Array, Hash or Time subclass's object
# converts through the #to_r or #to_int its class gives it, a Time through
# Time#to_r, and a value with no conversion raises CRuby's TypeError, in a
# program whose own #to_r reaches none of them, where each had read as an
# integer.
class Quarter < Array
  def to_r = Rational(3, 4)
end
class Tally < Hash
  def to_int = 7
end
class Stamp < Time; end
class Label < String
  def to_r = Rational(1, 2)
end
class Bare < Array; end
class Num
  def to_r = Rational(5, 6)
end

def conv(x)
  Rational(x)
rescue TypeError, ArgumentError => e
  [e.class, e.message]
end

def conv2(x, y)
  Rational(x, y)
rescue TypeError, ArgumentError => e
  [e.class, e.message]
end

vals = [Quarter.new, Tally.new, Stamp.at(3, 500000, :usec), Time.at(1, 250000, :usec),
        Label.new("7/3"), Bare.new, Num.new, [1], {a: 1}, :s, 4, 2.5, "9/4", nil]
vals.each { |v| p conv(v) }
p conv2(Quarter.new, 2), conv2(3, Quarter.new), conv2(Tally.new, Num.new)
p conv2([1], 2), conv2(Bare.new, 1), conv2(Time.at(3, 500000, :usec), 2)
