# A class or module value is an Object, which includes Kernel:
# `Klass.is_a?(Kernel)` is true, as it is for Object and BasicObject, and
# none of them is the class an instance_of? names.
class Ex
end
p Ex.is_a?(Kernel)
p Ex.is_a?(Module)
p Ex.kind_of?(Kernel)
p Kernel === Ex
p String.is_a?(Kernel)
p Comparable.is_a?(Kernel)
k = [Ex, 1][0]
p k.is_a?(Kernel)
p Ex.new.is_a?(Kernel)
p Ex.instance_of?(Object)
p Ex.instance_of?(Kernel)
p Ex.kind_of?(BasicObject)
p Comparable.kind_of?(Object)
