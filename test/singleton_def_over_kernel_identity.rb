# Kernel's method answers for an object until the def of its own has run, and for a dup.
class A; end
o = A.new
p o.tap { |x| p 1 }.equal?(o)
p o.itself.equal?(o), o.eql?(o), o.equal?(o), (o =~ 1 rescue :nm), o.instance_variable_defined?(:@a)
def o.tap = :own
def o.itself = :own
def o.eql?(x) = :own
def o.equal?(x) = :own
def o.instance_variable_defined?(x) = :own
p o.tap, o.itself, o.eql?(o), o.equal?(o), o.instance_variable_defined?(:@a)
d = o.dup
p d.itself == d, d.eql?(d), d.equal?(d), d.instance_variable_defined?(:@a)
