# spinel: reject-subclass: puts of an Array of Integer values, where the program reopens Integer#to_s, is not supported
# puts writes each element of an Array by its to_s, which the reopening
# redefines; the elements' own render would not call it: refused at the
# argument.
class Integer
  def to_s(*) = "INT"
end
puts [1, 2]
