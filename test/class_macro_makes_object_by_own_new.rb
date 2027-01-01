# A class macro keeps the object of the class's own new.
class Own
  attr_reader :name
  def initialize(name) = @name = name
  def self.new(name) = [:mine, super]
  def self.value(name)
    (@all ||= []) << new(name)
    define_method("#{name}?") { self.name == name }
  end
  value :red
  value :blue
  p @all.map { |kind, own| [kind, own.name, own.red?, own.blue?] }
end
