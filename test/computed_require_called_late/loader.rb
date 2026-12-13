module Loader
  def self.load_named(name)
    require name
  end

  def self.require_plugin(name) = require(File.join(__dir__, name))
  def self.load_plugins(names) = names.map { |n| require_plugin(n) }
  def self.again(names) = names.empty? ? [] : again(names.drop(1)) + [require_plugin(names[0])]
end

class PluginSet
  def initialize(names) = @names = names
  def load_all = @names.map { |n| require File.join(__dir__, n) }
end
