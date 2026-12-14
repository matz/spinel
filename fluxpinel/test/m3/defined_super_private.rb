# defined?(super) answers "super" for a private builtin method too.

class A
  def puts(*) = defined?(super)
  def initialize = ($init = defined?(super))
  def respond_to_missing?(*) = defined?(super)
  def nosuch = defined?(super)
end
a = A.new
p a.puts, $init, a.send(:respond_to_missing?, :x), a.nosuch

# The hooks of Class and Module.
class B
  def self.inherited(c) = ($inh = defined?(super))
  def self.method_added(n) = ($add ||= defined?(super))
  def self.nosuch = defined?(super)
  def x = 1
end
class B2 < B; end
p $inh, $add, B.nosuch
module M
  def self.included(b) = ($inc = defined?(super))
  def self.extended(b) = ($ext = defined?(super))
  def self.inherited(c) = defined?(super)
  def self.module_function(*) = defined?(super)
end
class C; include M; end
Object.new.extend(M)
p $inc, $ext, M.inherited(1), M.module_function

# The hook through a module that the singleton class prepends.
module HookH
  def inherited(child) = ($hook = [defined?(super), super])
end
class HookC; end
HookC.singleton_class.prepend(HookH)
class HookD < HookC; end
p $hook

# A subclass of BasicObject has no method of Kernel.
class BO < BasicObject
  def puts(*) = defined?(super)
  def initialize = ($binit = defined?(super))
  def nosuch = defined?(super)
end
b = BO.new
p b.puts, $binit, b.nosuch

# A private method of the program.
class A3
  private def bar = 1
end
class A4 < A3
  def bar = defined?(super)
end
p A4.new.bar
