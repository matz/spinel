class Foo < StandardError; end
class Bar < Foo; include Comparable; def <=>(o) = 1; end
def ge(x) = x >= 0
p ge(Bar.new("x"))
p ge(RuntimeError.new("x")) rescue p $!.class
