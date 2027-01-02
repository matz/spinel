# A conditional whose other branch is a begin with an ensure or a rescue that only raises.
class Box
  attr_accessor :x
end
b = Box.new
b.x = 5
p((b.x == 5 ? 3 : (begin; b.x.foo; ensure; p :e; end)))
p((b.x == 5 ? 2.5 : (begin; b.x.foo; rescue ArgumentError; raise; end)))
p((b.x == 5 ? "s" : (begin; raise "x"; ensure; p :e; end)))
p((b.x == 5 ? [1] : (begin; b.x.foo; ensure; p :e; end)))
p((b.x == 5 ? [3][4] : (begin; b.x.foo; ensure; p :e; end)))

v = if b.x == 5
  p 0
  :sym
else
  p 1
  begin
    b.x.foo
  ensure
    p :e
  end
end
p v

def pick(b)
  r = unless b.x == 6
    b.x + 1
  else
    p :six
    begin
      b.x.foo
    ensure
      p :e
    end
  end
  r + 1
end
p pick(b)
b.x = 6
begin
  p pick(b)
rescue NoMethodError => e
  p e.name
end
begin
  p((b.x == 5 ? 3 : (begin; b.x.foo; ensure; p :e; end)))
rescue NoMethodError => e
  p e.name
end
