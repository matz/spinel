# A private method for respond_to?, private_method_defined? and method_missing
def t(l) = puts("#{l}: #{(begin; yield; rescue StandardError, ScriptError => e; "#{e.class} #{e.message[/\A[^
]*/][0, 100].gsub(/0x\h+/, "")}"; end).inspect}")
class PrivR; def respond_to_missing?(n, a) = (($seen ||= []) << [n, a]; n == :pv || n == :puts); private def pv = 1; private def pw = 1; end
t(11) { o = PrivR.new; [o.respond_to?(:pv), o.respond_to?(:pw), o.respond_to?(:pv, true), o.respond_to?(:puts), o.respond_to?(:print), o.respond_to?(:print, true), $seen] }
t(12) { class Clr; def self.respond_to_missing?(n, a) = n == :define_method2 || n == :remove_const; end; [Clr.respond_to?(:remove_const), Clr.respond_to?(:include), Clr.respond_to?(:puts)] }
module Mx; end
class Module; private def zz_p = 1; def zz_u = 2; end
t(16) { s = Mx.singleton_class; [s.private_method_defined?(:zz_p), s.public_method_defined?(:zz_u), s.method_defined?(:zz_u), s.method_defined?(:zz_p), s.private_method_defined?(:include), s.private_method_defined?(:puts), s.method_defined?(:include), s.private_method_defined?(:nope), s.public_method_defined?(:name), s.private_method_defined?(:zz_p, false)] }
t(17) { Object.new.__send__(:method_missing, :x) }
t(18) { Object.new.__send__(:method_missing) }
t(19) { Object.new.__send__(:method_missing, "x") }
t(20) { "s".__send__(:method_missing, :foo, 1) }
t(21) { String.__send__(:method_missing, :foo) }
t(22) { Object.new.method_missing(:x) }
# Class undefines what is for a module alone, and a builtin class has its own methods first
class Plain; end
class Lower < Plain; end
module Alone; end
[Plain, Lower, String, Class, Module, Alone, Comparable].each do |c|
  s = c.singleton_class
  p [c, %i[refine module_function append_features extend_object prepend_features const_added].map { |m| s.private_method_defined?(m) }]
end
p [[Kernel, :puts], [Kernel, :pp], [File, :open], [IO, :select], [Integer, :new], [Plain, :new], [Plain, :puts], [Module, :allocate]].map { |c, m|
  s = c.singleton_class
  [m, s.private_method_defined?(m), s.public_method_defined?(m)]
}
