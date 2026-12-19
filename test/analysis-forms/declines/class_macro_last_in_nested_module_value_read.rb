# A class-body macro called last in a nested module whose value, the
# enclosing module's, is read (`x = module Outer .. end`): the macro's value
# is the program's, and the call stays as written.
module Configurable
  def self.included(mod) = mod.extend(ClassMethods)
  module ClassMethods
    def param(name, **opts)
      attr_accessor(name) unless opts[:skip]
    end
  end
end
x = module Outer
  module Inner
    include Configurable
    param :a
  end
end
p x
