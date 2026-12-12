# The forms that define a singleton method on Kernel, each after a call that ran before it.
def a = Kernel.sleep(0)
def b = Kernel.format("%d", 1)
def c = Kernel.Integer("7")
def d = Kernel.rand(1)   # never redefined: stays the builtin
p [a, b, c, d]

def Kernel.sleep(*) = :def_dot
class << Kernel
  def format(*) = :sclass
end
Kernel.singleton_class.send(:define_method, :Integer) { |*| :send_define_method }
p [a, b, c, d]
p [Kernel.method(:sleep).owner, Kernel.singleton_methods.include?(:format)]

# the def in a method that runs later
def e = Kernel.exit(3)
p (begin; e; rescue SystemExit => x; [:exit, x.status]; end)
def install = (def Kernel.exit(*) = :own_exit)
install
p e
