# a name by to_str in each method that takes one, and a class method that is not there
class K; def ok = 1; def self.sm = 2; end
class TS; def initialize(s) = @s = s; def to_str = @s + "pe"; end
def t(l)
  r = yield
  puts "#{l}: #{r.inspect.gsub(/0x\h+/, "XX")}"
rescue Exception => e
  puts "#{l}: #{e.class} #{e.message.gsub(/0x\h+/, "XX")}"
end
n = TS.new("no")
o = K.new
t(1) { K.method(n) }
t(2) { K.instance_method(n) }
t(3) { K.public_instance_method(n) }
t(4) { o.method(n) }
t(5) { o.public_method(n) }
t(8) { K.public_method(n) }
t(9) { K.alias_method(n, :ok) }
t(10) { K.alias_method(:zz, TS.new("mi")) }
t(11) { K.send(:remove_method, n); K.send(:remove_method, n) }
t(12) { K.send(:undef_method, TS.new("qq")) }
t(13) { K.define_method(TS.new("dd")) { 5 } }
t(14) { o.ddpe }
t(15) { K.const_get(TS.new("No")) }
t(16) { K.send(:public, TS.new("xx")) }
t(17) { K.send(:private_class_method, TS.new("yy")) }
t(18) { o.send(TS.new("vv")) }
t(19) { K.send(TS.new("ww")) }
t(20) { K.method("nope") }
t(21) { K.method(:nope) }
t(22) { K.class_variable_get(TS.new("@@c")) }
t(23) { o.instance_variable_get(TS.new("@i")) }
t(24) { K.instance_method("nope") }
t(26) { o.define_singleton_method(TS.new("ds")) { 6 } }
t(27) { o.method(TS.new("ds")).call }
t(28) { Object.const_defined?(TS.new("Zz")) }
puts "class methods"
class Kc; def self.sm = 2; def self.sn = 3; end
class Sub < Kc; end
module Mo; def self.mm = 1; end
t(1) { Kc.private_class_method(:nono) }
t(2) { Kc.public_class_method("nono") }
t(3) { Kc.private_class_method(:sm) }
t(4) { Kc.sm }
t(5) { Kc.private_class_method([:sn]) }
t(6) { Sub.public_class_method(:sm); Sub.sm }
t(7) { Kc.sm }
t(8) { Kc.private_class_method(:new); Kc.new }
t(9) { Kc.public_class_method(:new); Kc.new.class }
t(10) { Mo.private_class_method(:mm); Mo.mm }
t(11) { Mo.private_class_method(:zip) }
t(12) { Kc.private_class_method(:name); Kc.name }
t(13) { Sub.private_class_method(:allocate); Sub.allocate }
t(14) { Kc.private_class_method(:sm, :gone) }
# the builtin private and public methods of Class and Module are there
names = %i[private public protected inherited method_added method_removed singleton_method_added included extended prepended
           module_function refine append_features extend_object prepend_features const_missing initialize remove_const
           define_method attr_accessor include name new allocate instance_method puts raise method_missing to_s dup]
%i[private_class_method public_class_method].each do |call|
  names.each { |n| t("#{call} #{n}") { Class.new.send(call, n).class } }
  t("#{call} other") { Class.new.send(call, :other).class }
end
class Kp
  private_class_method :inherited, :method_added
end
%i[module_function refine append_features included private define_method inherited other].each do |n|
  t("module #{n}") { Module.new.private_class_method(n).class }
end
