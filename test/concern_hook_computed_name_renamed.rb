# A module with its own method of a relied name is found by the module
# itself, whatever `name` answers.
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

module Renamed
  extend Hook
  def self.included = :renamed_own
  def self.name = "friendly"
end

def call_on(object, name) = object.send(name)
p call_on(Renamed, "included")
