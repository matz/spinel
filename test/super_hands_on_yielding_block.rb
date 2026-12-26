# A bare super hands on the block its method was given, whose own yield still
# reaches the block a level further out.
class Base
  def each
    yield 1
    return if @stop
    yield 2
  end

  def self.each(&b)
    yield 7
  end
end

class Mid < Base
  def each(&b)
    super
    b.call(3)
  end

  def self.each
    super
    yield 8
  end

  def go; each { |x| yield x }; end
  def deep; go { |x| yield x + 10 }; end
  def self.go; each { |x| yield x }; end
end

class Low < Mid
  def each; super; yield 4; end
  def twice; each { |x| break x if x == 3; yield x }; end
end

Mid.new.go { |x| p x }
Low.new.go { |x| p x }
Low.new.deep { |x| p x }
Mid.go { |x| p x }
p Low.new.twice { |x| p x }
p Low.new.go { |x| break x * 5 if x == 2 }

def first_over(o)
  o.go { |x| return x if x > 1 }
  nil
end
p first_over(Low.new)

def outside(o); o.each { |x| yield x }; end
outside(Low.new) { |x| p x }

# ...and both methods hand theirs on.
class One
  def each; yield 1; end
  def go; each { |x| yield x }; end
end

class Three < One
  def each; super; yield 3; end
  def go; super; each { |x| yield x }; end
end
Three.new.go { |x| p x }

# The block names its method's &block.
class Direct < Base
  def each = super
  def go(&b) = each { |x| b.call(x) }
  def plus(&b) = go { |x| b.call(x + 5) }
end
Direct.new.go { |x| p x }
Direct.new.plus { |x| p x }
