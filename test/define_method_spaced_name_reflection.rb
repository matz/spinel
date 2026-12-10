# A define_method may name a method with a space, as the compiler's hidden
# helpers are named (`__smiv x=`, `__bind x`, `__noarg to_s`, ...); the
# program's own method is listed and answered like any other.
class A
  define_method(:"__smiv test") { 1 }
  define_method(:"__bind test") { 2 }
  define_method(:"__noarg test") { 3 }
  define_method(:"__kern test") { 4 }
end
p A.instance_methods(false).sort
p A.new.respond_to?(:"__smiv test")
p A.method_defined?(:"__bind test")
a = A.new
p [a.send(:"__smiv test"), a.send(:"__bind test"), a.send(:"__noarg test"), a.send(:"__kern test")]
