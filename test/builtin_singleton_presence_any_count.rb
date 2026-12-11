# A builtin's class method is there before a later private def of the name, whatever
# count the def or the reader takes: singleton_methods with and without an argument,
# respond_to? and defined? read the name's presence, not a call's count.

def ks = [Kernel.singleton_methods.include?(:sprintf), Kernel.singleton_methods(false).include?(:sprintf),
          Kernel.singleton_methods.include?(:Integer), Kernel.respond_to?(:sprintf), defined?(Kernel.sprintf)]
def mh = [Math.singleton_methods.include?(:hypot), Math.singleton_methods(true).include?(:hypot), defined?(Math.hypot)]
def fb = [File.singleton_methods.include?(:basename), File.respond_to?(:basename)]

p ks
p mh
p fb
# straight-line readers before the defs
p [Math.singleton_methods.include?(:sqrt), Math.singleton_methods(false).include?(:sqrt), Math.respond_to?(:sqrt)]
p [defined?(Math.sqrt), defined?(Math.zz), defined?(Kernel.zz)]

class << Kernel
  private def sprintf(*) = "m"
  private def Integer(*) = 0
end
class << Math
  private def hypot(a, b = 1) = 0
  private def sqrt(x) = 0
end
if ARGV.empty?
  class << File
    private def basename(*) = "b"
  end
end
def Math.zz = 1
def Kernel.zz = 2

p ks
p mh
p fb
p [Math.singleton_methods.include?(:sqrt), Math.singleton_methods(false).include?(:sqrt), Math.respond_to?(:sqrt)]
p [defined?(Math.sqrt), defined?(Math.zz), defined?(Kernel.zz)]
