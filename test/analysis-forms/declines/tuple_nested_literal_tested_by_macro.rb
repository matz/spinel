# A macro that tests the Array a tuple's Hash holds (`if opts[:default]`):
# the read in the unrolled copy names the object, but its value is not
# known at compile time. The call stays as written.
module Configurable
  def self.included(mod) = mod.extend(ClassMethods)
  module ClassMethods
    def param(name, type = nil, **opts)
      attr_accessor(name) if opts[:default]
    end
  end
end
TP = [
  [:fallbacks, :array, {default: []}],
  [:keys, :hash, {default: {}}],
]
class Job
  include Configurable
  TP.each { |name, type, opts| param(name, type, **opts) }
end
p Job.instance_methods(false).sort
