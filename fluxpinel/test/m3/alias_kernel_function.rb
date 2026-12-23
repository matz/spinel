# an alias of a module function in the singleton class of Kernel is public
mc = Kernel.singleton_class
mc.send :alias_method, :__orig, :system
mc.send(:define_method, :system) { |*a| [:stub, a] }
p Kernel.system("x")
mc.send :undef_method, :system
mc.send :alias_method, :system, :__orig
mc.send :undef_method, :__orig
p Kernel.system("true"), Kernel.system("true", {})
mc = File.singleton_class
mc.send :alias_method, :__orig, :exist?
mc.send(:define_method, :exist?) { |*a| [:stub, a] }
p File.exist?("x")
mc.send :undef_method, :exist?
mc.send :alias_method, :exist?, :__orig
mc.send :undef_method, :__orig
p File.exist?("x")
p Kernel.singleton_class.public_method_defined?(:system), Kernel.singleton_class.private_method_defined?(:system)
class A; private def pr = 1; def self.pc = 2; private_class_method :pc; end
A.send(:alias_method, :pr2, :pr)
p A.private_method_defined?(:pr2)
mc = Kernel.singleton_class; mc.send :alias_method, :sys2, :system
p Kernel.sys2("true"), mc.public_method_defined?(:sys2), Kernel.method(:sys2).owner
module Kernel; alias pp2 puts; end
p Kernel.private_method_defined?(:pp2), Object.private_method_defined?(:pp2)
begin; 1.pp2("x"); rescue => e; p e.message; end
begin; Kernel.pp2("x"); rescue => e; p e.message; end
class << Kernel; alias w2 warn; end
Kernel.w2; p Kernel.singleton_class.public_method_defined?(:w2)
