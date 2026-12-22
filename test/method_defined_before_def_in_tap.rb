# method_defined? asked before the reopening that defines the method has
# run: in the block of tap or then on a value of more than one type, in a
# condition there, and with a folded query of the name after the def.
class C; end
x = ARGV.empty? ? 5 : "s"
x.tap { p C.method_defined?(:m) }
x.then { p C.method_defined?(:m) }
x.tap { |v| p C.method_defined?(:m) }
y = 5
y.tap { if C.method_defined?(:m) then p 1 end }
y.tap { p(C.method_defined?(:m) ? 1 : 2) }
y.tap { puts(C.method_defined?(:m) ? "defined" : "absent") }
p C.method_defined?(:m)
class C; def m = 1; end
puts(C.method_defined?(:m) ? "defined" : "absent")
x.tap { p C.method_defined?(:m) }
y.tap { p(C.method_defined?(:m) ? 1 : 2) }
