class Acc
  attr_reader :n
  def initialize(n) = @n = n
  def twice = hidden * 2
  def self.helpers(*mods) = include(*mods)
  def self.front(mod) = prepend(mod)
  def self.kind = "acc"

  def self.set(name, value)
    singleton_class.class_eval do
      define_method(name) { value }
    end
  end

  def field(name, value)
    self.class.define_method(name) { value }
  end

  private

  def hidden = n
end
class Low < Acc
end
module Loud
  def twice = 1
end
