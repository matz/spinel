# An eval written on one object, or as a Struct or Data member, keeps its calls.
class W
  def go(s) = self.eval(s)
end
one = W.new
def one.eval(s) = [:own, s]
p one.go("1 + 2")

two = W.new
two.define_singleton_method(:eval) { |s| [:defined, s] }
p two.go("1 + 2")

Member = Struct.new(:eval)
begin
  Member.new(3).send(:eval, "1 + 2")
rescue ArgumentError => e
  p e.message
end

Field = Data.define(:eval)
begin
  Field.new(eval: 4).send(:eval, "1 + 2")
rescue ArgumentError => e
  p e.message
end
