# A bare call and a `self.` call in a class that undefines Object's method: a subclass's own def answers, and no
# other instance has one; `super` from the subclass finds none either.
def t = (yield rescue "#{$!.class}: #{$!.message}")
class Object; def foo = 4; end
class S; undef foo; def go = t { foo }; def go2 = foo; end
class U < S; def foo = 5; end
p t { S.new.foo }, S.new.go, t { S.new.go2 }, U.new.go, U.new.go2
class V < S; end
p V.new.go, t { V.new.go2 }
class W < S; def foo = super; end
p t { W.new.foo }, t { W.new.go2 }
class X; def foo = super + 1; end
p t { X.new.foo }
class Y; undef foo; def go = t { self.foo }; def self.mk = new.foo; end
p Y.new.go, t { Y.mk }
