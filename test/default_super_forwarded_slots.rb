# Bare super sees nil for omitted positional parameters until their
# defaults run. A later supplied keyword keeps its value.
class Parent
  def to_ary(a, b, c)
    [a, b.nil?, c.nil?]
  end

  def read(a, b, c, k:)
    [a, b, c, k]
  end
end

class Child < Parent
  def later
    puts "later"
    8
  end

  def to_ary(a = __method__, b = super, c = later)
    [b, c]
  end

  def read(a = 1, b = super, c = 9, k: later)
    [b, c, k]
  end
end

p [0].concat(Child.new, [3])
p Child.new.to_ary(:a, :b)
p Child.new.to_ary(:a, :b, nil)
p Child.new.read
p Child.new.read(k: 4)
