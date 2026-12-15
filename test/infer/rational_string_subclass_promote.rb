# Under --int-overflow=promote, Kernel#Rational(x, exception: false) of a
# String subclass's text past an sp_int answers the big Rational, as a
# String's does (a #to_r elsewhere in the program sends the subclass down
# its own path). Without promote the value is past what a Rational holds.
class Half
  def to_r = Rational(1, 2)
end
class Plain < String; end
p((Rational(Plain.new("9223372036854775808"), exception: false) rescue $!.class))
p Rational(Plain.new("x"), exception: false)
p Rational(Plain.new("1/3"), exception: false)
