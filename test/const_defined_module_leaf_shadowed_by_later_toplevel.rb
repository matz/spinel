module A; X = 1; end
class C1; include A; end
p A.const_defined?(:X)
p C1.const_defined?(:X)
X = 9
p Object.const_defined?(:X)
