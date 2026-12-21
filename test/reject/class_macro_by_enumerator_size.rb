# An Enumerator's size is what its size callable answers, a Class here: the
# call on it may run the class macro of the name with any name, which is
# refused.
module Configurable
  def param(name)
    attr_accessor(name)
  end
end

class Job
  extend Configurable
  param :path
end

Enumerator.new(-> { Job }) { |y| y << 1 }.size.param(["late", "x"][ARGV.size].to_sym)
p Job.new.respond_to?(:late)
