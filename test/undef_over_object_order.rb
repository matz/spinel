# An undef in a class before and after Object's definition of the name, the class's own def taken away again, and
# Object's method defined again or taken away.
def t = (yield rescue "#{$!.class}: #{$!.message}")
# the undef comes first, Object's method later; then the class gets its own
class C; def foo = 1; undef foo; end
p t { C.new.foo }
class Object; def foo = 4; end
p t { C.new.foo }, t { Object.new.foo }
class C; def foo = 7; end
p t { C.new.foo }
class C; remove_method :foo; end
p t { C.new.foo }
# Object's method redefined
class K; end
p t { K.new.foo }
class Object; def foo = 40; end
p t { K.new.foo }, t { C.new.foo }
# removed from Object
class Object; remove_method :foo; end
p t { K.new.foo }, t { C.new.foo }
