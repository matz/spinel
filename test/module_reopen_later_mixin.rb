# A `class Module` reopening's prepend, and an include a later reopening
# runs, reach every class and module through Module

module OverM
  def zz = :over
end

module SuperM
  def ww = [:pre, super]
end

class Module
  def zz = :early
  def ww = :own
end

class Module
  prepend OverM
  prepend SuperM
end

class Module
  module Concerning
    def concerning(topic) = "concerning #{topic} in #{name}"
  end
end

class Todo; end
module Mixed; end

p Todo.zz
p Mixed.zz
p Todo.ww
p Todo.respond_to?(:concerning)

class Module
  include Concerning
end

p Todo.respond_to?(:concerning)
p Todo.concerning(:tags)
p Mixed.concerning(:names)
