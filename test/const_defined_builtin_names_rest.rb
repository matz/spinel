class Bare < BasicObject; end
p Object.const_defined?(:Struct, false)
p Object.const_defined?(:Thread, false)
p Bare.const_defined?(:File)
p Bare.const_defined?(:Comparable)
p Object.const_defined?(:Set)
