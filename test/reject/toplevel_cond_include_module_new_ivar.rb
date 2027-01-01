# spinel: reject-unsupported: a call of a name that a mixin of main or Object defines
# An include under a condition of a module made by Module.new whose methods use
# an instance variable: Object's methods have no slot for it, so the module
# stays main's and the bare call is refused.
Counter = Module.new do
  def bump = (@n = (@n || 0) + 1)
  def seen = @n
end
include Counter if ARGV.empty?
p bump, seen
