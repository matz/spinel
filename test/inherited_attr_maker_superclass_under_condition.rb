# An attr_accessor an inherited class method makes on a subclass, where the
# superclass header is under a condition: the subclass that called it has
# the accessor, a sibling subclass does not.
if ARGV.empty?
  class Base
    def self.acc = attr_accessor(:path)
  end
end
class C < Base
  acc
end
class D < Base; end
p C.public_instance_methods(false).sort, D.new.respond_to?(:path), (D.new.path rescue :nomethod)
p D.method_defined?(:path), C.method_defined?(:path), C.instance_methods(false).sort
c = C.new
c.path = 1
p c.path
p C.superclass, D.superclass
