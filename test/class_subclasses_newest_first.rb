# Class#subclasses lists the classes newest first, as CRuby does, with
# classes made by Class.new at run time in the order they were made.
class Base; end
class S1 < Base; end
class S2 < Base; end
p Base.subclasses == [S2, S1]
p Base.subclasses.map(&:name)

class Root; end
class R1 < Root; end
def mk = Class.new(Root) { def hi = 1 }
a = mk
class R2 < Root; end
b = mk
p Root.subclasses.map { |k| k == a ? :a : k == b ? :b : k.name }
p Root.subclasses.size

# a constant written with Class.new(Top) is listed once the write has run
class Top; end
make = -> { Class.new(Top) }
x = make.call
class T1 < Top; end
y = make.call
p Top.subclasses.map { |k| k == x ? :x : k == y ? :y : k.name }
K = Class.new(Top)
class T2 < Top; end
p Top.subclasses.map { |k| k == x ? :x : k == y ? :y : k.name }

# a reopened class keeps its place; a class value no constant names
class S1 < Base; def x = 1; end
class S3 < Base; end
k = ARGV.size > 9 ? S1 : Base
p k.subclasses.map(&:name)
v = [Base, 1, "s"][ARGV.size]
p v.subclasses.map(&:name)

# a presence flag read as a boolean stays true or false
class Pres; end
class PA < Pres; end
class PB < Pres; end
p Object.const_defined?(:PB) == true
p (Object.const_defined?(:PA) & true), (Object.const_defined?(:PB) ^ true)
p Pres.subclasses

# a Class.new block sees its own class in the list, and a class the block makes is newer
class Bld; end
BK = Class.new(Bld) { p Bld.subclasses.size; BL = Class.new(Bld) }
p Bld.subclasses
