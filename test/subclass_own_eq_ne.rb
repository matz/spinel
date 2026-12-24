class A2 < Array
  def ==(o) = false
end
class S2 < String
  def ==(o) = false
end
a = A2.new([1]); b = A2.new([1])
p a != b
p a != [1]
p S2.new("a") != "a"
