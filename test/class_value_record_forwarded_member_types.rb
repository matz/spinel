P1 = Struct.new(:app, :opt)
P2 = Struct.new(:app, :opt)
D1 = Data.define(:app, :opt)
P3 = Struct.new(:app, :opt)
P4 = Struct.new(:app, :opt)

p P1.new(1, 2)
def mk1(r, *a, **k) = r.new("hello", *a, **k)
p mk1(P1.itself, "world")

p P2.new("a", "b")
def mk2(r, *a, **k) = r.new(123, *a, **k)
p mk2(P2.itself, 456)

p D1.new(1, 2)
def mk3(r, *a, **k) = r.new("hello", *a, **k)
p mk3(D1.itself, "world")

p P3.new(1, 2)
def mk4(r, *a, **k) = r.new(5, *a, **k)
p mk4(P3.itself, opt: 6)
p mk4(P3.itself)

p P4.new(1, 2)
def mk5(r, x, *a, **k) = r.new(x, *a, **k)
p mk5(P4.itself, nil, 6)
p mk5(P4.itself, 5, 7)
