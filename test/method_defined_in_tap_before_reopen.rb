# method_defined? asked in a block of tap, then or an iterator on a value
# in a variable, before the reopening that defines the method has run,
# answers false; after it, true.
class C; end
x = "s"
x.tap do
  puts(C.method_defined?(:m) ? "defined" : "absent")
end
[1].each do
  puts(C.method_defined?(:m) ? "defined" : "absent")
end
x.then { p C.method_defined?(:m) }
x.tap { if C.method_defined?(:m) then p 1 end }
a = [1]
a.each { p C.method_defined?(:m) }
class C; def m = 1; end
puts(C.method_defined?(:m) ? "defined" : "absent")
x.tap { p C.method_defined?(:m) }
