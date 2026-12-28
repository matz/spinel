# An override answers its block's nil where the method it overrides answers a
# number, and a break leaves the call from the override's block.
def tick
  yield 1
  yield 2
  2
end

class Object
  def tock(a)
    yield a
    1.5
  end
end

class A
  def mid(&b) = tick(&b)

  def unused
    tick { |x| puts x }
    tock(1) { |x| puts x }
    :done
  end

  def used
    r = tick { |x| x > 5 ? nil : x }
    s = tock(9) { |x| nil }
    t = mid { |x| x if x == 0 }
    [r, s, t, r.nil?]
  end

  def answered = tick { |x| nil }

  def left
    i = 0
    sum = 0
    while i < 4
      i += 1
      tick { |x| sum += x; break if sum > 3 }
      tock(i) { |x| break if x == 2; sum += x }
    end
    [i, sum]
  end

  def valued
    n = 0
    a = tick { |x| break x * 10 }
    b = tick { |x| y = tick { |z| break z + 1 }; break [x, y] }
    c = tock(n += 1) { |x| break [x, n] }
    d = mid { |x| break x * 3 }
    [a, b, c, d, n]
  end

  def first = tick { |x| break x }

  def cleaned
    tick { |x| break x }
  ensure
    puts "left"
  end
end

class B < A
  def tick
    r = yield(9)
    r
  end

  def tock(a) = yield(a + 10)
end

class C < B
  def tick
    yield 7
  ensure
    puts "out"
  end
end

[A, B, C, A].each do |k|
  o = k.new
  p k, o.unused, o.used, o.answered, o.left, o.valued, o.first, o.cleaned
end

# the same between two classes
class D
  def tack
    yield 1
    3
  end

  def go
    tack { |x| puts x }
    r = tack { |x| nil }
    r
  end
end

class E < D
  def tack = yield(9)
end

p D.new.go, E.new.go

# an override that passes its block on, beside a number of its own
class F
  def initialize(z) = @z = z

  def none
    r = tick { |x| nil }
    r
  end

  def text
    r = tick { |x| x.to_s }
    r
  end

  def tacked
    r = tack { |x| nil }
    r
  end

  def tack
    yield 1
    3
  end
end

class G < F
  def other = yield(5)

  def tick(&b)
    return 4 if @z
    other(&b)
  end

  def tack(&b)
    return 5 if @z
    other(&b)
  end
end

[F.new(true), G.new(true), G.new(false)].each { |o| p o.none, o.text, o.tacked }
