Object::P3 = { k: Class.new, j: nil }[:k]
p P3.name
h = { k: Class.new, j: nil, n: 1 }
Object::P6 = h[:k]
p P6.name
::P7 = h[:k]
p P7.name
p P6.equal?(P7)
module M; end
M::Q = { a: Module.new, b: "s" }[:a]
p M::Q.name
Object::P8 = h[:n]
p P8
