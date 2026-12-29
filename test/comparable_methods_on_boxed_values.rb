# between? and clamp that the program defines in Comparable, or in Object, on a value whose class only the run time
# knows: Comparable's def serves every value that has Comparable, Object's only one that has not.
class C
  include Comparable
  def <=>(x) = 0
end
class K; end
VALS = [1, "s", 2.5, 2**70, 3r, :a, Time.at(0), C.new, nil, [1], 1..2, K.new]
def show
  puts VALS.map { |v|
    begin
      r = yield v
      Symbol === r ? r.name : r.inspect
    rescue ArgumentError, NoMethodError => e
      e.class.name
    end
  }.join(" ")
end

class String
  def >(o) = :string
end
show { |v| v > 0 }

class Object
  def between?(a, b) = :object
end
show { |v| v.between?(1, 2) }
p 5.between?(1, 9), nil.between?(1, 2), "b".between?("a", "c")

module Comparable
  def clamp(a, b) = [:cmp, self.class, a, b]
end
show { |v| v.clamp(1, 2) }
p 1.clamp(1, 2), "s".clamp("a", "b"), :a.clamp(:a, :b), 3r.clamp(1, 2), 2.5.clamp(1, 2)
