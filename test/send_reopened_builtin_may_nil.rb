# `x.send(:m)` where x may be nil, with m in a reopened Exception: nil
# gets the top-level def and does not raise NoMethodError.
def foo = :top
class Exception; def foo = :ex; end
e = $!
p e.send(:foo)

def m(x)
  raise "b" if x
  nil
rescue => e
  e
end
p m(false).send(:foo)

def y = yield
r = y { begin; 1; rescue => e; end; e }
p r.send(:foo)
r = y { begin; raise "c"; rescue => e; end; e }
p r.send(:foo)
