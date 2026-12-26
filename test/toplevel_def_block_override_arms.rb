# The body of a top-level def runs in place where no subclass's override does.
# The override takes the block as a proc.
def tick(&b)
  yield 1
  :root
end

def early
  return yield(3) if block_given?
  :none
end

class A
  def low(&b) = tick(&b)
  def mid(&b) = low(&b)
  def own(&b) = self.tick(&b)

  def returned
    mid { |x| return x * 7 }
    :fell
  end

  def returned_self
    own { |x| return x * 7 }
    :fell
  end

  def ensured
    begin
      mid { |x| return x * 7 }
    ensure
      puts "left"
    end
    :fell
  end

  def broken = mid { |x| break x * 7 }

  def thrown = catch(:k) { mid { |x| throw :k, x * 7 } }

  def raised
    mid { |x| raise ArgumentError, "x#{x}" }
  rescue ArgumentError => e
    e.message
  end

  def counted
    sum = 0
    seen = []
    3.times do |i|
      tick do |x|
        next if i == 1
        tick { |y| sum += x * y + i }
        seen << x
      end
    end
    [sum, seen]
  end

  def deep
    all = []
    tick { |x| tick { |y| tick { |z| all << [x, y, z] } } }
    all
  end

  def answered = [early { |x| x + 1 }, early { |x| [x] }]
end

class B < A
  def tick(&b)
    b.call(2)
    :sub
  end

  def early = yield(5)
end

class C < B; end

[A, B, C].each do |k|
  o = k.new
  p k, o.returned, o.returned_self, o.ensured, o.broken, o.thrown, o.raised
  p o.counted, o.deep, o.answered
end

# an undef in a subclass of the class that overrides
def tock
  yield 1
  :root
end

class D
  def run = tock { |x| p x }
end

class E < D
  def tock = :sub
end

class F < E
  undef tock
end

[D, E, F].each do |k|
  p k.new.run
rescue NoMethodError
  p :gone
end
