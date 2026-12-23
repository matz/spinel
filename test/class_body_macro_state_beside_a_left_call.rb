# A class-body macro whose hook calls code the compile-time run leaves as
# written (`Registry.add(n)`), then reads its class's instance variables.
# Registry keeps the name in a list of its own, through a reader that has
# the name of the class's: no object the class holds is changed, so the
# macro is expanded with the values the class body gave.
module Registry
  @names = []
  def self.names = @names
  def self.add(n) = names << n
end

module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s } unless names.include?(name)
  end
end

class Base
  extend Macros
  @sfx = "a"
  @names = [:hidden]
  def self.sfx = @sfx
  def self.names = @names
  def self.declare(n)
    Registry.add(n) if n != :title
    nil
  end
  attribute :title
  attribute :body
  attribute :hidden
  attribute :note
end

p Base.instance_methods(false).sort
p Base.new.body_a, Base.new.note_a
p Registry.names, Base.names
