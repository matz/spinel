# Array.new and Hash[] take an object by its to_ary or to_hash
class Listy; def to_ary = [:a, :b]; end
class Pairs; def to_ary = [[1, 2], [3]]; end
class Mapy; def to_hash = { k: 1 }; end
class Both; def to_hash = { h: 1 }; def to_ary = [[:a, 1]]; end
class ArraySub < Array; end
class HashSub < Hash; end
p Array.new(Listy.new), ArraySub.new(Listy.new), ArraySub.new(Listy.new).class
p Hash[Mapy.new], HashSub[Mapy.new], HashSub[Mapy.new].class, Hash[Pairs.new], Hash[Both.new]
dyn = Object.new
def dyn.respond_to?(name, all = false) = name == :to_ary || super
def dyn.method_missing(name, *) = name == :to_ary ? [[7, 8]] : super
p Array.new(dyn), Hash[dyn]
class Wrong; def to_ary = 5; def to_hash = 6; end
class NilConv; def to_ary = nil; def to_hash = nil; def to_int = 2; end
class Size; def to_int = 3; end
def try = p(yield) && nil rescue p($!.class, $!.message)
try { Array.new(Wrong.new) }
try { Hash[Wrong.new] }
try { Array.new(NilConv.new) }
try { Hash[NilConv.new] }
try { Array.new(Size.new, 0) }
try { Array.new(2.9) }
try { Array.new("x") }
try { Array.new(nil) }
try { Hash[5] }
source = [1, 2]
copy = Array.new(source)
copy << 3
p source, Hash[[[:a, 1], [:b]]], Hash[{ z: 1 }], Hash[1, 2]
