# The Method of a class held among other values reports the class method's
# own parameters and arity, and a value that is no class has none of Class's.

class C; def self.two(a, b = 1) = [a, b]; end
class D < C; def self.two(x) = x; end
module M; def self.two = 0; end
class Obj; end

BX = [C, 1, D, M, String, "s", nil, [1], Obj.new]

[0, 2, 3].each do |i|
  m = BX[i].method(:two)
  p m.parameters, m.arity
end
[0, 2, 3, 4].each do |i|
  m = BX[i].method(:name)
  p m.parameters, m.arity, m.call
end
m = BX[0].method(:instance_methods)
p m.parameters, m.arity
m = BX[0].method(:superclass)
p m.parameters, m.arity
p BX[0].method(:hash).parameters

class Class; def zork(q) = q; end
class Module; def tag = "tag"; end
[1, 5, 6, 7, 8].each do |i|
  begin
    p BX[i].method(:zork).name
  rescue NameError => e
    puts e.message[/\Aundefined method '\w+'/]
  end
  begin
    p BX[i].method(:tag).name
  rescue NameError => e
    puts e.message[/\Aundefined method '\w+'/]
  end
end
p BX[0].method(:zork).call(3), BX[4].method(:tag).call, BX[3].method(:tag).call
p BX[0].method(:zork).parameters, BX[0].method(:zork).arity
