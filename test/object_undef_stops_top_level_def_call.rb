# An undef_method or undef of a top-level def's name in class Object takes the
# method away, so a bare call on main after it raises NameError. A later def of
# the name gives it back.
def foo = :top
p foo
class Object; undef_method :foo; end
p((foo rescue :gone))
[1].each { p((foo rescue :gone_in_block)) }
l = -> { (foo rescue :gone_in_lambda) }
p l.call

def top = 5
class Object; undef top; end
p((top rescue :nm))
def top = 6
p((top rescue :nm))

def takes(x) = x
class Object; undef_method :takes; end
p((takes(puts("arg")) rescue :gone))

def baz = 1
class Object; undef baz; end
begin
  baz
rescue NameError => e
  p e.class, e.name
end

def kept = :kept
def self.kept = :main_singleton
class Object; undef_method :kept; end
p kept
