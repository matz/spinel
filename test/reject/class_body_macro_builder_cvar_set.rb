# A class-body macro calling class_variable_set inside a Class.new block must
# not lower to a lexical class-variable write that clobbers the enclosing class.
class Module
  def set_cvar(v) = class_variable_set("@@#{'v'}", v)
end

class Outer
  @@v = :outer
  C = Class.new do
    set_cvar(:inner)
  end
end
p Outer.class_variable_get(:@@v)
