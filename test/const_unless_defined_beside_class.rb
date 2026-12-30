# `K = other unless defined?(::M::K)` where M has a class, a module or a
# constant K already: the write never runs, and K stays the class the
# module's own methods call.
module Store
  class State
    def self.make(x) = "made #{x}"
  end
  module Tools
    def self.name_of(x) = "tool #{x}"
  end
  LIMIT = 3
  module Ext
    class State
      def self.from(x) = [x, new.class]
    end
    module Tools; end
  end
  def self.make(x) = State.make(x)
  def self.tool(x) = Tools.name_of(x)
  def self.limit = LIMIT
end

module Store
  State = ::Store::Ext::State unless defined?(::Store::State)
  unless defined?(Store::Tools)
    Tools = ::Store::Ext::Tools
  end
  LIMIT = "none" unless defined?(::Store::LIMIT)
end
p Store.make(1), Store.tool(2), Store.limit
p Store::State.make(3), Store::Ext::State.from(4)
p Store::State.name, Store::Tools.name

module Parts
  class Other
    def self.which = "other"
  end
end
module Parts
  Named = ::Parts::Other unless defined?(::Parts::Named)
  Named = 5 unless defined?(::Parts::Named)
end
p Parts::Named.which
