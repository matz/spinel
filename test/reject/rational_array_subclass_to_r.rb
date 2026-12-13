# spinel: reject-unsupported: Kernel#Rational of a builtin's value or a builtin subclass's object that the program's #to_r, #to_int or method_missing may answer
class Own < Array
  def to_r = Rational(3, 4)
end
p Rational(Own.new)
