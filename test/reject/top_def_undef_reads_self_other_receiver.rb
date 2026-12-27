# spinel: reject-unsupported: which reads self, called on another receiver than main
# A top-level def that the program undefines stays main's: it is no method of
# Object's in the program, and a call of it on another receiver is refused.
def foo = @foo
@foo = 1
p "s".send(:foo)
undef foo
