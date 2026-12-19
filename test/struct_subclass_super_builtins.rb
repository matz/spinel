# super from a Struct class's own [], []=, ==, each, each_pair, to_h, to_a
# and inspect runs Struct's method on the members; a []= that hands its key
# and value to super types the members as a Struct store does.
class K < Struct.new(:a, :b)
  def [](k)
    super
  end

  def []=(k, v)
    super(k, v * 10)
  end

  def ==(o)
    super
  end

  def each
    puts "each"
    super
  end

  def each_pair(&blk)
    super
  end

  def to_h
    super
  end

  def to_a
    super
  end

  def inspect
    "K" + super
  end
end

k = K.new(1, 2)
p k[:a], k["b"], k[1], k[-1]
k[:a] = 5
k["b"] = 6
p k.to_a, k.to_h
p k == K.new(50, 60), k == K.new(1, 3), k == 3
r = k.each { |v| p v }
p r.equal?(k)
p k.each.class, k.map { |v| v + 1 }
k.each_pair { |n, v| p [n, v] }
p k.each_pair.to_a
p k
begin
  k[:zz]
rescue NameError => e
  p e.class, e.message
end
begin
  k[5]
rescue IndexError => e
  p e.class, e.message
end
begin
  k[:zz] = 1
rescue NameError => e
  p e.class, e.message
end

P = Struct.new(:x) do
  def [](k) = super
  def each = super
end
pt = P.new(7)
p pt[:x], pt[0]
pt.each { |v| p v }

class V < Struct.new(:n)
  def []=(k, v)
    super
  end
end
w = V.new(1)
w[0.0] = 5
p w
begin
  w[1.0] = 4
rescue IndexError => e
  p e.message
end

# a value of another type than the member's, stored through super
class A < Struct.new(:n, :f, :s, :o)
  def []=(k, v)
    super
  end

  def [](k) = super
end
x = A.new(1, 2.5, "s", nil)
x[:n] = "str"
x[:f] = 7
p x, x[:n], x[:f]

class Y < Struct.new(:n)
  def []=(k, v)
    super(k, v)
  end
end
y = Y.new(1)
y[:n] = :sym
p y

class M < Struct.new(:a, :b)
  def []=(k, v)
    super
  end
end
m = M.new(1, 2)
m[:a], m[:b] = 8, 9
p m
