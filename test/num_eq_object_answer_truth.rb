# Integer or Float == an object of the program: the object's own == answers,
# read for its truth, a nil or a String answer included.
class Box
  def ==(o)
  end
end
puts 5 == Box.new
puts 5 != Box.new
puts 2.5 == Box.new
class Yes
  def ==(o) = o
end
puts 5 == Yes.new
puts 0 == Yes.new
class Bool
  def ==(o) = o == 5
end
puts 5 == Bool.new
puts 6 == Bool.new
class Str
  def ==(o) = "yes"
end
puts 5 == Str.new
x = (3 == Box.new)
p x
