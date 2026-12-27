# Array() and a splat ask a String subclass's to_a, or its method_missing, also
# where the value comes out of a mixed Array and the program defines no to_ary
class Own < String
  def to_a = [:own, to_s]
end
class Below < Own; end
class Missing < String
  def respond_to_missing?(n, p = false) = n == :to_a || super
  def method_missing(n, *a) = n == :to_a ? [:missing, to_s] : super
end
class Passes < String
  def method_missing(n, *a) = super
end
class Nil < String
  def to_a = nil
end
class Hidden < String
  private def to_a = [:hidden]
end
class Wrong < String
  def to_a = 3
end
class Plain < String; end
def rest(*a) = a

p Array(Own.new("a")), Array(Missing.new("b")), Array(Passes.new("c")), Array(Nil.new("d"))
p [*Own.new("e")], rest(*Missing.new("f"))
[Own.new("g"), Below.new("h"), Missing.new("i"), Passes.new("j"), Nil.new("k"), Hidden.new("l"),
 Plain.new("m"), +"n", "o", :p, 1, nil].each do |v|
  p Array(v), [*v], rest(*v)
end
[Wrong.new("q"), "r"].each do |v|
  p Array(v)
rescue TypeError => e
  puts e.message
end
[Wrong.new("s"), "t"].each do |v|
  p [*v]
rescue TypeError => e
  puts e.message
end
