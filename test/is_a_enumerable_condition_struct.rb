# is_a?(Enumerable) and is_a?(Comparable) as a condition, on an object whose
# class takes the module from the builtin class above it.
Pair = Struct.new(:a, :b) do
  def many = self.is_a?(Enumerable) ? "many" : "one"
  def ordered = is_a?(Comparable) ? "ordered" : "not ordered"
end
class Named < Struct.new(:name)
  def many
    if is_a?(Enumerable)
      "many"
    else
      "one"
    end
  end
end
class Deep < Named; end
class Weight < Numeric
  def ordered = is_a?(Comparable) ? "ordered" : "not ordered"
  def many = kind_of?(Enumerable) ? "many" : "one"
end
Point = Data.define(:x) do
  def many = is_a?(Enumerable) ? "many" : "one"
end
class Plain
  def many = is_a?(Enumerable) ? "many" : "one"
end

pr = Pair.new(1, 2)
p pr.many, pr.ordered, Named.new("x").many, Deep.new("y").many
p Weight.new.ordered, Weight.new.many, Point.new(x: 1).many, Plain.new.many
puts "enumerable" if pr.is_a?(Enumerable)
puts "not enumerable" unless pr.is_a?(Enumerable)
p pr.is_a?(Enumerable) ? 1 : 2, pr.instance_of?(Enumerable) ? 1 : 2
nothing = [pr].find { |x| x.a == 5 }
p nothing.is_a?(Enumerable) ? 1 : 2
