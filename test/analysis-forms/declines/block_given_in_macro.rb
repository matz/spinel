# The class-body macro form declines: a macro that asks block_given? of the
# call's block.
class Base
  def self.param(name, &block)
    attr_accessor(name) if block_given?
  end
end
class C < Base
  param(:path) { 1 }
  param(:skipped)
end
p C.instance_methods(false).sort
