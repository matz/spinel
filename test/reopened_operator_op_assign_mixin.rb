# Operator-writes (`t op= x`) take builtin operators redefined through every
# reopening mechanism, each tested on a distinct operator so memoization cannot
# mask a missed branch:
#   +  : top-level Integer.prepend(M) across locals, ivars, globals, cvars,
#        array/hash elements, and attributes
#   -  : transitive include via module receiver call (WrapSub.include(BaseSub))
#   *  : `%w[*].each { |op| class_eval "def #{op}(o)..." }` (sce_pending_stmt_defines)
#   /  : `class Integer; def self.add_div_op` helper calling define_method
#   %  : define_method inside class Integer
#   ** : `included` hook (`def self.included(b)`) calling `b.define_method`
#   &  : `class << Integer` singleton helper calling define_method
#   |  : alias_method inside class Integer
#   ^  : alias keyword inside class Integer
#   << : `Object::Integer.send(:prepend, DynMod)` with `Module.new` + guarded `public def`
#   >> : `Integer.class_exec` inside a helper def (survives desugar_builtin_class_eval)

module DoublePlus
  def +(other)
    super(other).succ
  end
end
Integer.prepend(DoublePlus)

module BaseSub
  def -(other)
    99
  end
end

module WrapSub
end
WrapSub.include(BaseSub)

module PowHook
  def self.included(base)
    base.define_method(:**) { |other| 22 }
  end
end
Integer.include(PowHook)

DynMod = Module.new do
  if true
    public def <<(other)
      66
    end
  end
end
Object::Integer.send(:prepend, DynMod)

class Integer
  prepend WrapSub
  %w[*].each { |op| class_eval "def #{op}(other); 123; end" }
  define_method(:%) { |other| 77 }
  def custom_or(other) = 88
  alias_method :|, :custom_or
  def custom_xor(other) = 44
  alias ^ custom_xor

  def self.add_div_op
    define_method(:/) { |other| 33 }
  end
end
Integer.add_div_op

def install_rshift
  Integer.class_exec do
    def >>(other) = 11
  end
end
install_rshift

class << Integer
  def add_and_op = define_method(:&) { |other| 55 }
end
Integer.add_and_op

class Box
  @@c = 1
  attr_accessor :v
  def initialize
    @x = 1
    @v = 1
  end
  def bump_ivar
    @x += 5
    @x
  end
  def self.bump_cvar
    @@c += 5
    @@c
  end
end

x = 1; x += 5; p x
$g = 1; $g += 5; p $g
b = Box.new
p b.bump_ivar
p Box.bump_cvar
b.v += 5; p b.v
a = [1, 2]; a[0] += 5; p a
h = { k: 1 }; h[:k] += 5; p h

y = 10; y -= 3; p y
ml = 2; ml *= 3; p ml
dv = 10; dv /= 2; p dv
z = 3; z %= 4; p z
pw = 2; pw **= 3; p pw
an = 3; an &= 1; p an
w = 3; w |= 1; p w
xr = 3; xr ^= 1; p xr
sh = 3; sh <<= 1; p sh
sr = 3; sr >>= 1; p sr
