# A class-body macro calls a method of the class whose one branch runs on
# the macro's argument and only writes the class's state. The run leaves
# the call as written, ahead of the define_method it makes; the method
# the name reads (sfx) is the one the class holds, as nothing the call
# runs redefines it.
module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end

class Base
  extend Macros
  def self.sfx = "a"
  def self.names = (@names ||= [])
  def self.declare(n)
    names << n if n == :body
  end
  attribute :title
  attribute :body
end

p Base.instance_methods(false).sort
p Base.names
p Base.new.body_a
