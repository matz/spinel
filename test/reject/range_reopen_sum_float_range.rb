# A sum the program defines in Range, called on a Range of Floats: the
# Float Range's own sum is in front of the reopening, so the call is
# refused. (CRuby prints :mine.)
class Range
  def sum(*) = :mine
end
p (1.0..2.0).sum
