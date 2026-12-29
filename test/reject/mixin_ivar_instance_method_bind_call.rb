# An instance variable written via Object.instance_method(:instance_variable_set)
# can store a Module or Class, so a prepend on the instance variable is a load
# effect and is refused before a reopen with an extended hook.
module Hooks
  def self.extended(base)
    base.class_eval do
      @hooks = []
    end
  end
end

module AS
  extend Hooks
end

module Added
  def greet = :from_added
end

class Target
  def greet = :from_target
end

class Rules
  def initialize
    @plurals = []
  end

  def sneak(m)
    Object.instance_method(:instance_variable_set).bind_call(self, :@plurals, Target)
    @plurals.prepend(m)
  end
end

module Infl
  extend self
  def inflections
    yield Rules.new
  end
end

Infl.inflections { |x| x.sneak(Added) }

module Infl
  extend self
end

p AS.instance_variable_get(:@hooks)
p Target.new.greet
