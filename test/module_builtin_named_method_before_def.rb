# A module's method named like a builtin class's (size, b) that a later
# reopening of the module defines is not there before it, on the module
# and on the classes that include it, when every includer is a plain
# class of the program's (one no builtin answers the name on).
module M
  def a = 1
  p instance_methods(false).sort, method_defined?(:size)
end
class K; include M; end
p M.instance_methods(false).sort, M.method_defined?(:size), K.method_defined?(:size)
p K.new.respond_to?(:size), (K.new.size rescue :nm), (K.new.b rescue :nm)
module M
  def size = 3
  def b = 4
end
p M.instance_methods(false).sort, M.method_defined?(:size), K.new.size, K.new.b
