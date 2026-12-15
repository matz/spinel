class PluginSet
  def initialize(names) = @names = names
  def load_all = @names.map { |n| require File.join(__dir__, n) }
end
