source = Object.new
class << source
  LIMIT = 5
  autoload :Later, "./never_loaded"
  def limit = LIMIT
  alias again limit
  def nesting = Module.nesting
end
copy = source.clone
original = source.singleton_class
other = copy.singleton_class
p other.constants(false).sort, other.const_get(:LIMIT), other.autoload?(:Later)
p original.const_source_location(:LIMIT) == other.const_source_location(:LIMIT)
p copy.nesting == [other], source.nesting == [original]
p copy.method(:limit).owner == other, copy.method(:again).owner == other
original.send(:remove_const, :LIMIT)
original.const_set(:LIMIT, 6)
p source.limit, copy.limit, copy.again, copy.clone.limit, source.clone.limit
other.send(:remove_const, :LIMIT)
other.const_set(:LIMIT, 7)
p source.limit, copy.limit, copy.again
p source.dup.singleton_class.constants(false)

original.prepend(Module.new)
with_prepend = source.clone
p with_prepend.singleton_class.constants(false).sort, with_prepend.limit
original.send(:remove_const, :LIMIT)
original.const_set(:LIMIT, 8)
p with_prepend.singleton_class.const_get(:LIMIT), with_prepend.limit
