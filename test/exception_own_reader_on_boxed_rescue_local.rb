# The readers only an exception answers (UncaughtThrowError#tag and
# #value, LocalJumpError#reason) on a rescue binding the program also
# writes otherwise, which holds its value boxed
e = RuntimeError.new
e = e.itself
begin; throw :y; rescue UncaughtThrowError => e; p e.tag; end
begin; throw :z, 5; rescue UncaughtThrowError => e; p [e.tag, e.value]; end
x = [e, 1][0]
p x.tag
begin
  [1, e][0].tag
rescue NoMethodError => m
  p m.class
end
r = RuntimeError.new("r")
r = r.itself
begin; raise "s"; rescue => r; end
begin
  r.value
rescue NoMethodError => m
  p m.class
end
def m2 = proc { return 1 }
f = RuntimeError.new
f = f.itself
begin; m2.call; rescue LocalJumpError => f; p f.reason; end
p f.message.class
