# A class macro whose guard reads a constant that a module_eval of a String may
# write again: the method holding it is called through a Method of a computed
# name, so the guard is not decided.
module Limits
  RESERVED = [:id].freeze

  def self.set(name, val)
    module_eval("#{name} = #{val}")
  end
end

$VERBOSE = nil
name = "s" + ["et", ""][ARGV.size]
Limits.method(name).call("RESERVED", "[:path]")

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
