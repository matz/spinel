# max, min and sort of builtin values ask the <=> the program gives Object
class Object
  def <=>(o) = inspect <=> o.inspect
end
p true <=> false, nil <=> true, ({ a: 1 } <=> { a: 2 }), (1..2) <=> (1..3)
a = [true, true]
p a.max, a.sort
p [true, false].max, [true, false].min
p [nil, true].max
p [{ a: 1 }, { a: 2 }].max
p [1..2, 1..3].max
p [3, 1, 2].max
