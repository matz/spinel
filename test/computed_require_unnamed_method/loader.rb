module Loader
  # Nothing calls this: its require never runs.
  def self.load_named(name)
    require name
  end
end

class PluginSet
  def initialize(names) = @names = names
  def names = @names
  # Nor this, though PluginSet objects are made.
  def load_all
    @names.each { |n| require n }
  end
end
