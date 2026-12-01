# Enumerable#chunk compares consecutive block keys with prev_key == cur_key
# (even when == is not called directly elsewhere), and pattern-form
# slice_before / slice_after reach === (class pattern) and == (Object#===).

class ChunkKey
  def initialize(i)
    @i = i
  end

  def number
    @i
  end

  def ==(other)
    @i < other.number
  end

  def inspect
    "K(#{@i})"
  end
end

class SymKey
  def initialize(v)
    @v = v
  end

  attr_reader :v

  def ==(other)
    @v == other.v
  end

  def inspect
    "S(#{@v})"
  end
end

class EvenClassPat
  def self.===(x)
    x.even?
  end
end

class EqPat
  def initialize(target)
    @target = target
  end

  def ==(other)
    @target == other
  end
end

# 1. Array#chunk with asymmetric == (prev == cur)
p [1, 2, 3, 2, 1].chunk { |i| ChunkKey.new(i) }.to_a

# 2. Array#chunk with symmetric ==
p [1, 1, 2, 2, 1].chunk { |i| SymKey.new(i) }.to_a

# 3. Hash#chunk with asymmetric == (prev == cur)
h = { a: 1, b: 2, c: 3, d: 2 }
p h.chunk { |_k, v| ChunkKey.new(v) }.to_a

# 4. Array#chunk iterated with .each
seen = []
[1, 2, 3, 1].chunk { |i| ChunkKey.new(i) }.each { |k, grp| seen << [k.number, grp] }
p seen

# 5. Pattern-form slice_before / slice_after with class === and instance ==
p [1, 2, 3, 4, 5].slice_before(EvenClassPat).to_a
p [1, 2, 3, 4, 5].slice_after(EvenClassPat).to_a
p [1, 2, 3, 2, 4].slice_before(EqPat.new(2)).to_a
p [1, 2, 3, 2, 4].slice_after(EqPat.new(2)).to_a

# 6. nil, :_separator, and :_alone keys split groups without invoking prev == key
class StrictKey
  def initialize(v)
    @v = v
  end

  attr_reader :v

  def ==(other)
    raise "unexpected nil" if other.nil?
    other.is_a?(StrictKey) && @v == other.v
  end

  def inspect
    "T(#{@v})"
  end
end

p [1, 2, 3, 4].chunk { |i| i == 2 ? nil : StrictKey.new(1) }.to_a
p [1, 2, 3, 4].chunk { |i| i == 2 ? :_separator : StrictKey.new(1) }.to_a
p [1, 2, 3, 4].chunk { |i| i == 2 ? :_alone : StrictKey.new(1) }.to_a
