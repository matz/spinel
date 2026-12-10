# A class-body macro whose hook calls a method that a def or an alias under a `method_defined?` guard would make too:
# where the guard is decided not to run it, the load record leaves that def or alias out (a dropped def refused the next
# macro, a dropped alias crashed the compiler)
module Macros
  def attribute(name)
    declare(name)
    define_method(name) { "#{name}!" }
  end
end

class Stamp
  def text = "now"
  alias label text
end

class Stamp
  alias label text unless method_defined?(:label)
  def text = "never" unless method_defined?(:text)

  if method_defined?(:text)
    def kind = "kept"
  else
    def kind = "dropped"
    alias_method :label, :text
  end
end

class Time
  def xmlschema(digits = 0) = "never" unless method_defined?(:xmlschema)
  alias iso8601 xmlschema unless method_defined?(:iso8601)
end

class Todo
  extend Macros
  def self.declare(name) = (@at ||= []) << "#{name} #{Stamp.new.label} #{Stamp.new.kind} #{Time.at(0).utc.iso8601}"
  def self.at = @at
  attribute :title
  attribute :body
end

p Todo.new.title, Todo.new.body
puts Todo.at
p Stamp.new.text
