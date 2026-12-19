# A tuple's Hash holding an Array literal in a program that defines Hash#[]
# again: a copy's read of the table's place would call it, where the loop's
# `each` does not. The loop stays as written.
class Hash
  alias_method :orig_aref, :[]
  def [](k) = (k == :default ? :redefined : orig_aref(k))
end
module Configurable
  def self.included(mod) = mod.extend(ClassMethods)
  module ClassMethods
    def param(name, type = nil, **opts)
      attr_accessor(name)
      (@defaults ||= {}).store(name, opts.fetch(:default))
    end
    def defaults = @defaults
  end
end
TP = [
  [:fallbacks, :array, {default: []}],
]
class Job
  include Configurable
  TP.each { |name, type, opts| param(name, type, **opts) }
end
p Job.instance_methods(false).sort, Job.defaults
