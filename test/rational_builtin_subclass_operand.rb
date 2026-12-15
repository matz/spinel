# Kernel#Rational of an object of an Array, Hash or String subclass, in a
# program whose own class defines #to_r: the subclass's object converts as
# its builtin does, not as an address

class Half
  def to_r = Rational(1, 2)
end
p Rational(Half.new)

class Seq < Array; end
class Table < Hash; end
class Text < String
  def to_r = Rational(5, 6)
end
class Plain < String; end

p((Rational(Seq.new) rescue $!))
p((Rational(Table.new) rescue $!))
p Rational(Text.new("7"))
p Rational(Plain.new("3/4"))
p((Rational(Plain.new("x")) rescue $!))
p Rational(Seq.new, exception: false)
p Rational(Plain.new("x"), exception: false)
p Rational(Plain.new("1/3"), exception: false)

class Moment < Time; end
p Rational(Moment.at(3))

# a builtin's own value takes the same path
p((Rational([1]) rescue $!))
p((Rational(:s) rescue $!))
p((Rational(true) rescue $!))
p Rational({a: 1}, exception: false)

# a nil the operand may hold is nil under exception: false, the TypeError
# without it
maybe = ARGV.empty? ? nil : Seq.new
p Rational(maybe, exception: false)
p((Rational(maybe) rescue $!))
