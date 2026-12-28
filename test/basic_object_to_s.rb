# An object of a class under BasicObject that has no to_s: every conversion to a String raises
class Bo < BasicObject; end
class Bt < BasicObject; def to_s = "bt"; end
def t(name)
  puts "#{name}: #{yield.inspect}"
rescue NoMethodError, TypeError, ArgumentError, NotImplementedError, NameError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
t("interp bo") { "#{BasicObject.new}" }
t("interp sub") { "#{Bo.new}" }
t("interp own") { "#{Bt.new}" }
t("interp var") { b = BasicObject.new; "a#{b}c" }
t("interp boxed") { [Bo.new, 1].map { |b| "#{b}" } }
t("interp boxed basic") { [BasicObject.new, 1].map { |b| "#{b}" } }
t("bo to_s") { BasicObject.new.to_s }
t("bo sub to_s") { Bo.new.to_s }
t("bo inspect") { BasicObject.new.inspect }
t("String()") { String(BasicObject.new) }
t("puts") { puts Bo.new }
t("join") { [Bo.new].join }
t("sym interp") { :"#{Bo.new}" }
t("format") { format("%s", Bo.new) }
class Bn < BasicObject; def to_s = 3; end
class Bk < BasicObject; include ::Kernel; end
class Bo2 < Bo; end
t("non string") { "#{Bn.new}".sub(/0x\h+/, "") }
t("kernel") { "#{Bk.new}".sub(/0x\h+/, "") }
t("sub sub") { "#{Bo2.new}" }
t("sub sub boxed") { [Bo2.new, 1].map { |x| "#{x}" } }
t("puts boxed") { puts [Bo.new, 1][0] }
t("puts own") { puts Bt.new }
t("print") { print Bo.new }
t("puts bare") { puts BasicObject.new }
t("puts array") { puts [Bo.new] }
t("String sub") { String(Bo.new) }
t("String own") { String(Bt.new) }
t("plus") { "a" + Bo.new }
t("append") { +"a" << Bo.new }
t("error msg") { Integer(Bo.new) }
t("undefined") { Bo.new.foo }
t("raise") { raise Bo.new }
t("ivar") { @b = Bo.new; "#{@b}" }
class Late; def initialize(b) = @b = b; def show = "<#{@b}>"; end
t("in a method") { Late.new(Bo.new).show }
t("in a method own") { Late.new(Bt.new).show }
class Mm < BasicObject; def method_missing(n, *a) = n == :to_s || n == :to_str ? "from mm" : super; end
t("String method_missing") { String(Mm.new).class }
t("sub method_missing") { "#{Mm.new}".class }
