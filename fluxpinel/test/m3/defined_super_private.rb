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

# The hooks of BasicObject for a singleton method: the super does nothing.
h = Object.new
def h.singleton_method_added(n) = (super if defined?(super))
def h.singleton_method_removed(n) = [defined?(super), super]
def h.singleton_method_undefined(n) = [defined?(super), super]
p h.send(:singleton_method_added, :x), h.send(:singleton_method_removed, :x), h.send(:singleton_method_undefined, :x)

# A method that the program gives to a builtin class stands in for the
# builtin method: no super after BasicObject, one after Object.
class BasicObject
  def initialize(*) = ($sd = defined?(super))
end
class BO2 < BasicObject; end
BO2.new
p $sd
class Object
  def puts(*) = ($sp = defined?(super))
end
puts 1
p $sp

# A singleton method of a builtin class goes on to the methods of Class.
def BasicObject.singleton_method_removed(n) = defined?(super)
def Object.puts(*) = defined?(super)
p BasicObject.singleton_method_removed(:x), Object.puts

# A hook that the program gives to BasicObject itself has no super.
class BasicObject
  def singleton_method_removed(n) = super
end
begin
  Object.new.__send__(:singleton_method_removed, :x)
rescue NameError => e   # (CRuby 4.0.10 raises a NoMethodError, but now and then a plain NameError)
  p e.name
end
