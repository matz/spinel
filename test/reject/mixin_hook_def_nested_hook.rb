# A hook that includes a module whose own hook defines a method, for an
# include under a condition: refused.
module Outer
  def self.included(base)
    base.include(Inner)
  end
end
module Inner
  def self.included(base)
    base.class_eval { def zz = 1 }
  end
end
class K
  include Outer if ARGV.any?
end
p K.new.respond_to?(:zz)
