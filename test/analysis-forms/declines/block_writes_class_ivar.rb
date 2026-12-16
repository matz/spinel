# The class-body macro form declines: a block the call passes on, which runs
# with the class as self, writes an instance variable of the class that a
# guard of the macro reads after it.
class Registry
  def self.add(&b) = b.call
end
class C
  @flag = false
  def self.param(name, &block)
    Registry.add(&block)
    attr_reader name unless @flag
  end
  param(:x) { @flag = true }
end
p C.method_defined?(:x)
