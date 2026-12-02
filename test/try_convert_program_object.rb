# Array.try_convert, Hash.try_convert and Regexp.try_convert call a program
# object's #to_ary, #to_hash and #to_regexp (public or not); nil from the
# method is nil, another class is a TypeError, and no method is nil.

class Point
  def to_ary = [1, 2]
  def to_hash = {x: 1}
end

class NilAry; def to_ary = nil; end
class BadAry; def to_ary = 5; end
class PrivAry; private def to_ary = [:priv]; end
class SubAry < PrivAry; end
class NilHash; def to_hash = nil; end
class BadHash; def to_hash = "no"; end
class Pat; def to_regexp = /ab/; end
class BadPat; def to_regexp = 1; end
class Plain; end

p Array.try_convert(Point.new)
p Hash.try_convert(Point.new)
p Array.try_convert(NilAry.new)
begin
  Array.try_convert(BadAry.new)
rescue TypeError => e
  p e.message
end
p Array.try_convert(PrivAry.new)
p Array.try_convert(SubAry.new)
p Array.try_convert(Plain.new)
p Hash.try_convert(NilHash.new)
begin
  Hash.try_convert(BadHash.new)
rescue TypeError => e
  p e.message
end
p Hash.try_convert(Plain.new)
p Regexp.try_convert(Pat.new)
begin
  Regexp.try_convert(BadPat.new)
rescue TypeError => e
  p e.message
end
p Regexp.try_convert(Plain.new)

# a value known only at run time, and a class known only at run time
[Point.new, [3, 4], 5, nil].each { |v| p Array.try_convert(v) }
p [Array, Hash, Regexp].map { |k| k.try_convert(Plain.new) }
p [Array, Hash].map { |k| k.try_convert(Point.new) }
