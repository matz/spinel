# A Range with a program object at one end and a number at the other read
# the object as 0 (Object.new..67 was 0..67); CRuby raises "bad value for
# range" when the ends do not compare (an object whose <=> takes the number
# would build a Range in CRuby; this representation has nowhere to hold it,
# and says so with a NotImplementedError). 0 ** a
# negative Rational was Infinity, CRuby's ZeroDivisionError. Complex.rect
# and .polar given a Symbol built (0+0i), CRuby's TypeError "not a real".
def t; yield; rescue Exception => e; "#{e.class}: #{e.message[0, 60]}"; end
o = Object.new
p t { Object.new..67 }, t { Range.new(o, 67) }, t { [o, 1].first..67 }, t { 1..[o, 1].first }, t { true..1 }, t { [o, 1].first..:sym }
o2 = [Object.new, 1]
p t { Range.new(o2.first, o2.first).class }, t { (o2.first..o2.first).class }, t { (1..o2.first).begin }
p t { Random.new.rand(Object.new..67) }
p t { Rational(0, 1) ** Rational(-3, 2) }, t { 0 ** Rational(-1, 2) }, t { Rational(0, 1) ** Rational(-2, 1) }
p t { [Rational(0, 1), 1].first ** Rational(-1, 3) }, t { [0, 1].first ** Rational(-1, 2) }, t { Rational(0, 1) ** Rational(1, 2) }, t { Rational(0, 1) ** -2.0 }
p t { Complex.rectangular(:sym) }, t { Complex.rectangular(0, :sym) }, t { Complex.rect(:a, 1) }, t { Complex.polar(:sym) }, t { Complex.polar(1, :sym) }
p t { Complex.rectangular([:sym, 1].first) }, t { Complex.polar([:sym, 1].first, 0) }, t { Complex.rectangular("1") }
p Complex.rectangular(1, 2), Complex.polar(1, 0)
# The same object at both ends of a Range built through a class value, and a
# class whose own <=> refuses even itself. A Numeric of the program's own is
# a real number to Complex.polar, by its #to_f.
class NeverCompares; def <=>(o) = nil; end
class TwoNum < Numeric; def to_f = 2.0; end
never = NeverCompares.new
range_class = [Range, String].first
p t { range_class.new(o, o).begin.equal?(o) }, t { Range.new(o, o).end.equal?(o) }
p t { range_class.new(never, never).class }, t { Range.new(never, never).class }
p Complex.polar(1, TwoNum.new) == Complex.polar(1, 2.0), Complex.polar(1, [TwoNum.new, "a"].first) == Complex.polar(1, 2.0)
p t { Complex.polar(1, [Object.new, 1].first) }
# Each such part keeps its value and is no Integer, whichever way it is typed.
two = [TwoNum.new, "a"].first
parts = [Complex.rect(two, 1).real, Complex.rect(1, two).imaginary, Complex.rect(two).real, Complex.polar(two, 0).real,
         Complex.rect(TwoNum.new, 1).real, Complex.rect(TwoNum.new, two).imaginary, Complex.polar(TwoNum.new, 0).real]
p parts.map { |x| x.to_f }, parts.map { |x| x.is_a?(Integer) }
# A #to_f whose answer is known only at run time, or can be nil.
class Holder < Numeric; def initialize(x) = @x = x; def to_f = @x; end
class Maybe < Numeric; def initialize(x) = @x = x; def to_f = (@x > 1 ? 1.5 : nil); end
texts = [Holder.new("no"), Holder.new(nil)]
p Complex.polar(1, Holder.new(2.5)) == Complex.polar(1, 2.5), Complex.rect(Holder.new(2.5), 1).real.to_f, texts.size
p Complex.rect(Maybe.new(2), 1).real.to_f, Math.sqrt(Maybe.new(2)).round(3)
begin; Math.sqrt(Maybe.new(0)); rescue TypeError => e; p e.class; end

# A blank slate has no <=>, even with itself: NoMethodError, not a Range.
class Blank < BasicObject; end
bl = [Blank.new, 1].first
p t { Range.new(bl, bl) }
# An object whose <=> takes only the real other end, both ends boxed: a Range of objects.
class OnlyFive; def <=>(o) = o == 5 ? -1 : nil; end
of = [OnlyFive.new, 1].first
five = [5, "x"].first
p t { Range.new(of, five).end }
# The same object at both ends still asks a builtin subclass's own <=>.
class Refuses < Array; def <=>(other) = nil; end
rf = [Refuses.new, 1].first
p t { Range.new(rf, rf).class }
