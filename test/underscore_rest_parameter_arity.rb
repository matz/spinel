# A `*__r` or `**__kw` the program writes leaves the count of the other parameters judged.
def r(a, *__r) = [a, __r]
def k(a, **__kw) = [a, __kw]
def b(__a, *__r, __z, k: 1, **__kw) = [__a, __r, __z, k, __kw]
def o(*__r) = __r
def w(**__kw) = __kw
def e = (p yield) rescue puts("#{$!.class}: #{$!.message}")
e { r }
e { r(1, 2) }
e { k }
e { k(1, 2) }
e { k(1, z: 2) }
e { b(1) }
e { b(1, 2, 3, q: 4) }
e { o(1, 2) }
e { w(1) }
e { w(a: 1) }
class C
  def initialize(a, **__kw) = @a = [a, __kw]
  attr_reader :a
end
e { C.new }
e { C.new(1, 2) }
e { C.new(1, x: 2).a }
