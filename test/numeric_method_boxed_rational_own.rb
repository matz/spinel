# A Rational or a Complex held boxed (an element of a mixed Array) calls
# its class's own method of a name Numeric has too, as an unboxed one does:
# the class's own method comes ahead of its superclass's. One whose class
# has none calls Numeric's, though the other class has its own.
class Numeric
  def rank = :numeric
end
class Rational
  def rank = :rational
end
p 3r.rank
x = [3r, 1][0]
p x.rank
[3r, 1, 2.5].each { |v| p v.rank }

class Numeric
  def kind = :numeric
end
class Complex
  def kind = :complex
end
class Float
  def kind = :float
end
[3r, 1i, 1, 2.5, 2**70].each { |v| p v.kind }
