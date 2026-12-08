# Array source walk with a seeded attr_reader ivar that reads itself
# (`@v = @v.dup`), mutually cyclic ivars, and a multi-slot global chain
# reaching a fresh array or ARGV at the walk's depth limit.

class SelfDup
  attr_reader :v
  def initialize
    @v = [1, 2]
  end
  def refresh
    @v = @v.dup
  end
end

sd = SelfDup.new
sd.refresh
alias_v = sd.v
alias_v << "ok"
p sd.v

class SwapBox
  attr_reader :a, :b
  def initialize
    @a = [10]
    @b = [20]
  end
  def swap
    t = @a
    @a = @b
    @b = t
  end
end

sb = SwapBox.new
sb.swap
x = sb.a
x << "hi"
p sb.a
p sb.b

$s1 = [100]
$s2 = $s1
$s3 = $s2
$s4 = $s3
$s5 = $s4
$s6 = $s5
chain = $s6
chain << "end"
p $s1
p $s6

class SixIvarRing
  attr_reader :a, :f
  def initialize
    @a = [1]
    @b = @a
    @c = @b
    @d = @c
    @e = @d
    @f = @e
    @a = @f
  end
end

sr = SixIvarRing.new
sr.f << "ok"
p sr.a
p sr.f
