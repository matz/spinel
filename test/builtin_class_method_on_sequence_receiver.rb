# A builtin class's or module's class method on a receiver written as a
# sequence or a begin that ends with the constant: the statements before it
# run first, then the call on the constant.
p (nil; Math).sqrt(16.0)
p (nil; Integer).sqrt(16)
p (nil; File).basename("a/b")
p (nil; Time).at(0).to_i
p begin; Math; end.sqrt(16.0)
p (puts "side"; Math).sqrt(16.0)
begin
  (nil; Process).kill
rescue ArgumentError => e
  p e.class
end
p (nil; Data).define(:a, :b).new(a: 1, b: 2).b
p (nil; Struct).new(:a).new(1).a
p (puts "a"; Data).define(:a, :b).new(a: 1, b: 2).b
p (puts "b"; Struct).new(:a).new(1).a
p (nil; Data.define(:c)).new(c: 3).c

def side = (puts "c"; 1)
p (side; Integer).sqrt(25)
p [(nil; Math).sqrt(4.0), (side; File).basename("x/y")]
x = begin; puts "d"; Math; end.cbrt(27.0)
p x
p (nil; Math::PI).round(2)

class Foo
  def self.cm(v) = v * 2
end
p (nil; Foo).cm(4)
p (side; Foo).cm(5)
