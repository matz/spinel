# A class-body macro calling class_variable_set inside a local Class.new or
# Module.new block (rewritten to a synthetic ClassNode/ModuleNode with
# block_made_body = 1) must not lower to a lexical class-variable write.
class Module
  def set_cvar(v) = class_variable_set("@@#{'v'}", v)
end

class Outer
  @@v = :outer
  c = Class.new do
    set_cvar(:inner)
  end
  p c.class_variable_defined?(:@@v)
end
p Outer.class_variable_get(:@@v)
