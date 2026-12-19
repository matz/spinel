# A class-body macro called last in a module nested in another module or
# class, with a guard that leaves the macro's value nil for some names
# (`attr_accessor(name) unless opts[:skip]`): the nested body's value is the
# enclosing body's, which a statement after it throws away, so the macro is
# taken as for a module at the top level.
module Configurable
  def self.included(mod) = mod.extend(ClassMethods)
  module ClassMethods
    def param(name, **opts)
      attr_accessor(name) unless opts[:skip]
    end
  end
end
module Outer
  module Inner
    include Configurable
    param :a
  end
end
class Holder
  module Params
    include Configurable
    param :b
    param :c, skip: true
  end
end
class Job
  include Outer::Inner
  include Holder::Params
end
j = Job.new
j.a = 1
j.b = 2
p j.a, j.b, Outer::Inner.instance_methods(false).sort, Holder::Params.instance_methods(false).sort
