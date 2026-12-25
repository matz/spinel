# zip copies each converted operand as far as the receiver reached at the start, before the next one runs.
class Held
  def initialize(a) = @a = a
  def to_ary = @a
end
G = [1, 2]
e = Enumerator.new { |y| G[0] = 9; y << 5; y << 6 }
p [0].zip(Held.new(G), e)
H = [1, "x"]
e2 = Enumerator.new { |y| H[0] = 9; y << 5; y << 6 }
p [0].zip(Held.new(H), e2)
p [0].zip([Held.new(H), 1][0], [e2, 1][0])
K = [1, 2]
e3 = Enumerator.new { |y| K[0] = 9; y << 5; y << 6 }
p [0].zip(K, e3)
class Untyped
  def initialize(a) = @a = a
  def to_ary = @a
end
p [0, 1].zip(Untyped.new([3, 4]))
p [0, 1].zip(Untyped.new(["x"]))
begin; p [0, 1].zip(Untyped.new(nil)); rescue TypeError => e; p e.message; end
begin; p [0, 1].zip(Untyped.new(3)); rescue TypeError => e; p e.message; end
R1 = [0, 1]
class Grow
  def to_ary = (R1 << 2 if R1.size < 3; [7, 8, 9])
end
p R1.zip([Grow.new, 1][0], [[4, 5, 6], 1][0])
Q = [0, 1]
p Q.zip([4, 5, 6], Enumerator.new { |y| Q << 5 if Q.size < 3; y << 1; y << 2; y << 3 })
p [0, 1].zip([], Untyped.new([3]), [])
p [0, 1].zip([5, 6], [1.5, 2.5], %w[a b c], Untyped.new([3, 4, 5]))
p [0, 1].each_with_index.to_a.zip([1, 2].each, [3, 4].map)
R2 = [0, 1]
class Grow2
  def to_ary = (R2 << 2 if R2.size < 3; [7, 8, 9])
end
p R2.zip(Grow2.new, [4, 5, 6])
S2 = [0, 1]
class Shrink
  def to_ary = (S2.pop; [7, 8, 9])
end
p S2.zip(Shrink.new, [4, 5, 6])
def mark(s) = (puts s; s)
def arr(s) = (puts s; [s])
class Conv
  def initialize(a) = @a = a
  def to_ary = (puts "conv"; @a)
end
p [0].zip([mark("first")], Conv.new([1]), arr("last"))
p [0].zip([*arr("s1")], Conv.new([1]), arr("last"))
