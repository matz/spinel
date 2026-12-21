class C; end
x = 5
x.tap do
  puts(C.method_defined?(:m) ? "defined" : "absent")
end
(nil; 5).tap do
  puts(C.method_defined?(:m) ? "defined" : "absent")
end
s = "s"
s.then { puts(C.method_defined?(:m) ? "defined" : "absent") }
[1].each do
  puts(C.method_defined?(:m) ? "defined" : "absent")
end
class C; def m = 1; end
x.tap { puts(C.method_defined?(:m) ? "defined" : "absent") }
puts(C.method_defined?(:m) ? "defined" : "absent")
