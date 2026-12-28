# The check beside an expanded hook does not call a program's reopened
# `Module#===`.
module Hook
  def append_features(base)
    super
    base.class_eval(&@blk) if instance_variable_defined?(:@blk)
  end

  def included(base = nil, &block) = base.nil? ? @blk = block : super
end

module Greeter
  extend Hook
  included { def hi = :hi }
end

class Person
  include Greeter
end
p Person.new.hi

class Module
  def ===(_other)
    puts "==="
    false
  end
end

def call_on(object, name) = object.send(name)
p call_on(String, "name")
