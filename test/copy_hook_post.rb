# spinel: gc-stress
# A copy hook gets one positional argument. A required post gets the
# original even when an optional and a rest precede it.
class CopyPost
  attr_reader :v
  def initialize = @v = 7
  def initialize_copy(delta = 1, original)
    @v = original.v + delta
  end
end
p CopyPost.new.dup.v
p CopyPost.new.clone.v

class RestPost
  def initialize_copy(*rest, original)
    p [rest, original.class]
  end
end
RestPost.new.dup
RestPost.new.clone

class CombinedPost
  def initialize_copy(a = 2, b = a + 1, *rest, original, tag: original.class)
    p [a, b, rest, tag]
  end
end
class ChildPost < CombinedPost
end
CombinedPost.new.dup
ChildPost.new.clone
[ChildPost.new, 1].first.dup

class SpecificPost
  def initialize_dup(flag = :dup, other)
    p [flag, other.class]
  end
  def initialize_clone(flag = :clone, other, freeze: false)
    p [flag, other.class, freeze]
  end
end
SpecificPost.new.dup
SpecificPost.new.clone(freeze: true)

class ArrayCopy < Array
  def initialize_copy(original = 0)
    puts :unexpected
  end
  def initialize_dup(original)
    p [:dup, original.class]
  end
end
class HashCopy < Hash
  def initialize_copy(original = 0)
    puts :unexpected
  end
  def initialize_clone(original, freeze: nil)
    p [:clone, original.class, freeze]
  end
end
ArrayCopy.new.dup
HashCopy.new.clone(freeze: false)

class Contents < Array
  def initialize_dup(src)
    p [size, frozen?]
    super
    p size
  end
  def initialize_clone(src, freeze: nil)
    p [size, frozen?, freeze]
    self << 9
  end
end
values = Contents.new([7])
p values.dup
copy = values.clone(freeze: true)
p copy, copy.frozen?

class IndexCopy < Hash
  def initialize_clone(src, freeze: nil)
    p [size, frozen?, freeze]
    super
    p size
  end
end
index = IndexCopy.new
index[:k] = 4
p index.clone(freeze: true).frozen?
