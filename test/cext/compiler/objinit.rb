require_relative "objinit"

class Object
  private def initialize(value = "none")
    puts "Object#initialize(#{value})"
  end
end

class Empty
end

p ObjectInit.blank(Object).class
p ObjectInit.build(Object, 1).class
p ObjectInit.blank(Empty).class
p ObjectInit.build(Empty, 2).class
