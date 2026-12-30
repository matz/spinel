# A class's own class_eval, class_exec, module_eval or instance_eval, called on
# a constant, takes the block; a class without one runs it as Module's.
class Reg
  @list = []
  def self.class_eval(name = :none, &blk)
    @list << [name, blk]
    self
  end
  def self.run = @list.map { |n, b| [n, b.call(n)] }
end
Reg.class_eval(:a) { |n| n.to_s * 2 }
Reg.class_eval { |n| n.size }
p Reg.run

module Outer
  class K
    def self.class_exec(x = 0) = [__method__, x, yield]
    class << self
      def instance_eval(&b) = [:ie, b.call]
    end
  end
  class L < K
    def self.class_exec(x = 0) = [:l, x, yield]
  end
  class P < K; end
  p K.class_exec { 1 }, L.class_exec(3) { 4 }, P.class_exec(5) { 6 }
  def self.go = K.instance_eval { 7 }
end
p Outer.go, Outer::P.instance_eval { 8 }
p Outer::K.singleton_methods.sort

module Hook
  def module_eval(*a) = [:hook, a]
end
class X
  extend Hook
end
p X.module_eval { def made = 1 }
p X.method_defined?(:made)

# the block's def stays where it is written, not in the class
class Quiet
  def self.class_eval = :own
end
p Quiet.class_eval { def zed = 5 }
p Quiet.method_defined?(:zed)

class Plain
  @iv = 4
end
p Plain.class_eval { |*z| @iv }, Plain.instance_eval { @iv }, Plain.class_exec(2) { |n| @iv + n }
Plain.class_eval { def zed = 6 }
p Plain.new.zed

# ahead of the def, Module's
class Late; end
p Late.class_eval { 9 }
class Late
  def self.class_eval = :late
end
p Late.class_eval { 9 }
