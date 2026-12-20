# Enumerable on a Struct whose written each yields the members in order:
# plain, guarded with to_enum, returning self, in a `class X < Struct` base,
# and with one member.
S1 = Struct.new(:a, :b) do
  def each
    yield a
    yield b
  end
end

class S2 < Struct.new(:a, :b)
  def each
    return to_enum(:each) unless block_given?

    yield a
    yield b
  end
end

S3 = Struct.new(:a, :b) do
  def each
    yield a
    yield b
    self
  end
end

class Opts < Struct
  def each
    yield a
    yield b
  end
end
S4 = Opts.new(:a, :b)

S5 = Struct.new(:a) { def each; yield a; end }

[S1, S2, S3, S4].each do |k|
  o = k.new(3, 1)
  p o.each_with_index.to_a
  p(o.each_with_index { |x, i| p [x, i] }.class)
  p(o.map { |x| x * 2 })
  p o.min, o.sort, o.first, o.include?(1), o.lazy.map { |x| x + 1 }.to_a
end

o = S5.new(3)
p o.each_with_index.to_a, o.map { |x| x }, o.first
