# puts writes each element of an Array by its to_s, which the reopening
# redefines: the elements are written through it, as CRuby's are.
class Integer
  def to_s(*) = "INT"
end
puts [1, 2]
