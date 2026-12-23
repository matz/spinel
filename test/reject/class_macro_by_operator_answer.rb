# An operator the program defines may answer a Class: the call on what it
# answers may run the class macro of the name with any name, which is
# refused.
class Tag
  def +(_other) = Job
end

module Configurable
  def param(name)
    attr_accessor(name)
  end
end

class Job
  extend Configurable
  param :path
end

(Tag.new + 1).param(["late", "x"][ARGV.size].to_sym)
p Job.new.respond_to?(:late)
