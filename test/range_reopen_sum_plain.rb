# A sum the program defines in Range that does not call super, on a
# Range of Strings and of Integers.
class Range
  def sum(*) = :mine
end
p ("a".."b").sum, (1..2).sum, ("a".."b").sum("")
r = ("c".."d")
p r.sum
