# A class macro whose guard reads a constant that a module_eval of a String may
# write again: the method holding it is called by an alias, so the guard is not
# decided.
module Limits
  RESERVED = [:id].freeze

  def self.set(name, val)
    module_eval("#{name} = #{val}")
  end
end

class << Limits
  alias assign set
end
$VERBOSE = nil
Limits.assign("RESERVED", "[:path]")

module Params
  def param(name)
    attr_accessor(name) unless Limits::RESERVED.include?(name)
  end
end

class Job
  extend Params
  param :path
end

p Job.new.respond_to?(:path)
