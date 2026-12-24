# include and extend that the program redefines
class Module
  alias_method :__include, :include
  def include(*mods) = (puts "patched"; __include(*mods))
end
class A; include Comparable; end
module Kernel
  alias_method :__extend, :extend
  def extend(*mods) = __extend(*mods)
end
Object.new.extend(Comparable)
puts "ok"

# module_function through an alias, and the methods that Class has ahead of Module
class Module
  alias_method :__module_function, :module_function
  def module_function(*names) = __module_function(*names)
end
module Funcs
  def one = 1
  def two = 2
  module_function :one
  module_function :two, :one
end
p Funcs.one, Funcs.two, Funcs.private_instance_methods.sort
class Module
  def new(*) = :module_new
  def superclass = :module_superclass
end
class Plain; p new.class, superclass; end
p Plain.new.class, Plain.superclass
