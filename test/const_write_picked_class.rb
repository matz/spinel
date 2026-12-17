# A constant written a class picked out of an Array literal by a literal
# index (or the last value of a parenthesized list) names that class:
# `class X::Helper` defines the class under it, and `class X` reopens it.
class Foo; end
Point = [Foo, 1][0]
class Point::Helper; end
p Point::Helper
class Point; def hi = 1; end
p Foo.new.hi

Last = [1, Foo].last
p Last::Helper
Par = (1; Foo)
p Par::Helper

Pt = [Struct.new(:x), 1][0]
module Tools
  class Pt::Helper; end
  class Helper; end
end
p Pt::Helper, Tools::Helper

Anon = [Class.new, 1][0]
class Anon; def hi = 2; end
p Anon.new.hi

Pair = [Data, 1][0].define(:a)
class Pair; def self.make = new(a: 1); end
p Pair.make.to_h
