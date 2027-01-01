# The name of a method that an interpolation spells by the program's own Integer#to_s is not known when it compiles
class Integer
  def to_s = "z"
end
class C
  [1, 2].each { |i| define_method("m#{i}") { 5 } }
end
p C.new.respond_to?(:m1), C.new.respond_to?(:mz)
