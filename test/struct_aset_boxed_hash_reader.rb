# `h[key] = string` through a boxed receiver that a reader answers: the
# reader's only definer is an attr of a Hash, so the receiver is no Struct,
# though the program has a Struct with a String member (Etc::Group's, from
# the etc package) that such a store would copy into.
require "etc"
class ShellState
  attr_accessor :aliases
  def initialize = @aliases = {}
end
class Context
  def initialize(state)
    @state = state
  end
  def alias_cmd(arg)
    name, value = arg.split("=", 2)
    value = value.sub(/\A(['"])(.*)\1\z/, '\2')
    instance_variable_get(:@state).aliases[name] = value
    value << "!"
    instance_variable_get(:@state).aliases[name]
  end
  def state = @state
end
c = Context.new(ShellState.new)
p c.alias_cmd("ll='ls -l'")
p c.state.aliases
p Etc.getgrgid(Process.gid).gid == Process.gid
