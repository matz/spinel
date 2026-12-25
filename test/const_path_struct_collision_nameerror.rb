module A; end
module B; end
A::Y = Class.new { def hi = "A::Y" }
B::Y = Struct.new(:a)
p B::Y.new(3).to_a
p A::Y.new.hi
