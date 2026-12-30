# super_method taken before the class above defines the method finds what is behind it then.
module A; def read = :a; end
class P; include A; end
class C < P; def read = :c; end
top = C.new.method(:read)
saved = top.super_method
class P; def read = :new; end
p saved.call

module A2; def read = :a; end
class P2; include A2; end
class C2 < P2; def read = :c; end
top = C2.new.method(:read)
p top.super_method.call
class P2; def read = :new; end
p top.super_method.call
p C2.new.read
p P2.new.read
