module A; X = 1; end
module B; X = 3; end
p A.const_defined?(:X), B.const_defined?(:X)
p A.const_get(:X), B.const_get(:X)
p [A, B].all? { |m| m.const_defined?(:X) }
