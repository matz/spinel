# undef_method in a module: the name must be a method of the module or of an
# ancestor of it. A module has no Object among its ancestors, so to_s and ==
# are missing there, while a builtin module that it includes has its own.

def show(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue NameError => e
  puts "#{label}: #{e.class}: #{e.message.sub(/#<Module:0x\h+>/, "anon")}"
end

module UndefToS
  show("module undef to_s") { undef_method :to_s; :ok }
end

module UndefOwn
  def hi = 1
  show("module undef own") { undef_method :hi; :ok }
end

module UndefComparableEq
  include Comparable
  show("module undef Comparable ==") { undef_method :==; :ok }
end

module UndefEnumMap
  include Enumerable
  show("module undef Enumerable map") { undef_method :map; :ok }
end

module UndefEqBare
  show("module undef bare ==") { undef_method :==; :ok }
end

module UndefNope
  show("module undef nope") { undef_method :nope; :ok }
end

module UndefPuts
  show("module undef puts") { undef_method :puts; :ok }
end

module UndefIncluded
  include UndefOwn
  show("module undef included own") { undef_method :hi; :ok }
end

module UndefInspectModule
  show("module undef inspect") { undef_method :inspect; :ok }
end

show("module remove_method to_s") { Module.new { remove_method :to_s } }

class UndefClassToS
  show("class undef to_s") { undef_method :to_s; :ok }
end

p [:class_to_s_undefined, UndefClassToS.new.respond_to?(:to_s)]

module UndefKernelPuts
  include Kernel
  show("module undef Kernel puts") { undef_method :puts; :ok }
end

# A module that includes Kernel has Kernel's methods, not BasicObject's:
# == and the other BasicObject names are missing there, while to_s, inspect
# and hash of Kernel are not.
module KernelEq
  include Kernel
  show("include Kernel undef ==") { undef_method :==; :ok }
end

module KernelEqual
  include Kernel
  show("include Kernel undef equal?") { undef_method :equal?; :ok }
end

module KernelInstanceEval
  include Kernel
  show("include Kernel undef instance_eval") { undef_method :instance_eval; :ok }
end

module KernelSend
  include Kernel
  show("include Kernel undef __send__") { undef_method :__send__; :ok }
end

module KernelMethodMissing
  include Kernel
  show("include Kernel undef method_missing") { undef_method :method_missing; :ok }
end

module KernelInitialize
  include Kernel
  show("include Kernel undef initialize") { undef_method :initialize; :ok }
end

module KernelToS
  include Kernel
  show("include Kernel undef to_s") { undef_method :to_s; :ok }
end

module KernelInspect
  include Kernel
  show("include Kernel undef inspect") { undef_method :inspect; :ok }
end

module KernelHash
  include Kernel
  show("include Kernel undef hash") { undef_method :hash; :ok }
end

# A second undef of a name that the module or an ancestor already undefines
# is missing, as CRuby finds the undef entry. A private method of a builtin
# module (Math#sqrt) is a method of the module: undef takes it.
module DoubleUndefMap
  include Enumerable
  undef_method :map
  show("module undef map again") { undef_method :map; :ok }
end

module DoubleUndefToS
  include Kernel
  undef_method :to_s
  show("module undef to_s again") { undef_method :to_s; :ok }
end

module IncludeMathSqrt
  include Math
  show("include Math undef sqrt") { undef_method :sqrt; :ok }
end

module IncludeMathSqrtKeyword
  include Math
  show("include Math undef sqrt keyword") { eval("undef sqrt"); :ok }
end

module IncludeMathCos
  include Math
  show("include Math undef cos") { undef_method :cos; :ok }
end

show("reopen Math undef sqrt") { Math.module_eval { undef_method :sqrt }; :ok }

class DoubleUndefClassToS
  undef_method :to_s
  show("class undef to_s again") { undef_method :to_s; :ok }
end

# an undef entry behind a builtin definition in lookup order is not found first
module UndefsMap
  def map; end
  undef_method :map
end

module EnumAheadOfEntry
  include UndefsMap
  include Enumerable
  show("builtin module ahead of an undef entry") { undef_method :map; :ok }
  show("then undef again") { undef_method :map; :ok }
end

class ClassEnumAheadOfEntry
  include UndefsMap
  include Enumerable
  show("class, builtin module ahead of an undef entry") { undef_method :map; :ok }
  show("class, then undef again") { undef_method :map; :ok }
end

module EntryAheadOfEnum
  include Enumerable
  include UndefsMap
  show("undef entry ahead of a builtin module") { undef_method :map; :ok }
end

module UndefsSqrtPuts
  def cos; end
  def puts; end
  undef_method :cos, :puts
end

module MathAheadOfEntry
  include UndefsSqrtPuts
  include Math
  include Kernel
  show("private builtin ahead of an undef entry") { undef_method :cos; :ok }
  show("Kernel ahead of an undef entry") { undef_method :puts; :ok }
end

module UndefsLength
  def length; end
  undef_method :length
end

class Array
  include UndefsLength
end

show("builtin class ahead of an undef entry") { Array.send(:undef_method, :length); :ok }
show("builtin class, then undef again") { Array.send(:undef_method, :length); :ok }
