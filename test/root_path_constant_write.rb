# A top-level `::X = v` or `Object::X = v` is read as `X = v` is.
class Base
  def hi = "hi"
end
::Impl = Base
obj = Base.new
case obj
when Impl then puts "hit"
else puts "miss"
end
p obj.is_a?(Impl), Impl === obj, obj.kind_of?(::Impl), obj.instance_of?(Object::Impl)
p Impl, Impl.name, Impl.new.hi

class Child < Impl; end
p Child.new.hi, Child.superclass

class Oops < StandardError; end
Object::Problem = Oops
begin
  raise Oops, "x"
rescue Problem => e
  puts "rescued #{e.class}"
end

Object::Point = Struct.new(:a)
p Point, Point.name, Point.new(1)

[1].each { ::Late = 2 }
p Late

module Holder
  ::Outer = 3
  Inner = 4
end
p Outer, Holder::Inner

# a read ahead of the write keeps the old reading
p defined?(Ahead)
::Ahead = Base
p defined?(Ahead), Ahead

# a call no class method takes, or a path read of a top-level name, leaves the write as before
::Bare = Base
begin; Bare.members; rescue NoMethodError => e; puts e.message; end
::Rec = Struct.new(:a)
::Alias2 = Rec
begin; Rec::Alias2; rescue NameError => e; puts e.message; end

# a second write by a multiple assignment's `::X` target keeps the old reading
class MwBase; end
class MwOther; end
::Mw = MwBase
::Mw, mw_rest = MwOther, nil
case MwBase.new
when Mw then p :hit
else p :miss
end
p Mw

# a Struct's `[]` builds with the constant made plain
::Pair = Struct.new(:a)
pair = Pair[1]
p pair.is_a?(Pair), Pair === pair, pair.a
