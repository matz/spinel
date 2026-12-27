# a `block_given?` given by `define_singleton_method` is asked from a method of the object
o = Object.new
o.define_singleton_method(:block_given?) { :own }
o.define_singleton_method(:probe) { block_given? }
p o.probe
