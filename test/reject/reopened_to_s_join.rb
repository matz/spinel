# spinel: reject-subclass: join of an Array of Integer values, where the program reopens Integer#to_s, is not supported
# Array#join converts each element by its to_s, which the reopening
# redefines; the join would not call it: refused at the receiver.
class Integer
  def to_s(*) = "INT"
end
p [1, 2].join(",")
