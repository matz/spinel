# A raise that names self hands the exception the object itself as its
# receiver: self escapes, so its class is no value object, and the
# receiver sees the writes initialize makes after the raise.

class A
  def initialize(x)
    if x
      @a = 1
    else
      nothing_here
    end
  end
  def a = @a + 1
end
p A.new(true).a
p((A.new(false) rescue :ne))

class B
  def initialize(x)
    nothing_here if x
    @b = 7
  end
  def b = @b
end
p B.new(false).b
begin
  B.new(true)
rescue NameError => e
  p e.message
  p e.receiver.class
end

class C
  def initialize
    begin
      nothing_here
    rescue NameError
      @c = 9
    end
  end
  def c = @c
end
p C.new.c

class D
  def initialize(x)
    @d = x
    missing_call(x) if x > 1
  end
  def d = @d
end
p D.new(1).d
begin
  D.new(2)
rescue NoMethodError => e
  p e.message
  p e.receiver.d
end

# a visibility raise names self too
class E
  def initialize(x)
    @e = x
    public_send(:hid) if x > 1
  end
  def e = @e
  private def hid = 3
end
p E.new(1).e
begin
  E.new(2)
rescue NoMethodError => e
  p e.message
  p e.receiver.e
end

# the receiver of a raise rescued inside initialize, read after it ends
class G
  def initialize
    @g = 1
    begin
      nothing_here
    rescue NameError => e
      $err = e
    end
    @g = 7
  end
  def g = @g
end
o = G.new
p o.g, $err.receiver.g

# the same with the write in an ensure
class H
  def initialize(x)
    @h = 1
    nothing_here if x
  ensure
    @h = 7
  end
  def h = @h
end
p H.new(false).h
begin; H.new(true); rescue NameError => e; p e.receiver.h; end

# a private method's raise, then a write
class I
  def initialize
    @i = 1
    begin; public_send(:hid); rescue NoMethodError => x; $x = x; end
    @i = 2
  end
  def i = @i
  private def hid = 3
end
p I.new.i, $x.receiver.i

# a raise in a method initialize calls, rescued there
class J
  def initialize(x)
    @j = x
    setup(x)
    @j = 9
  end
  def setup(x)
    nothing_j if x > 1
  rescue NameError => e
    $e = e
  end
  def j = @j
end
p J.new(2).j, $e.receiver.j

# a raise in a lambda, a proc or a block in initialize names self too
class L
  def initialize
    @l = 1
    f = -> { nothing_a }
    begin; f.call; rescue NameError => e; $la = e; end
    g = proc { nothing_b }
    begin; g.call; rescue NameError => e; $lb = e; end
    h = -> { -> { nothing_c }.call }
    begin; h.(); rescue NameError => e; $lc = e; end
    [1].each { begin; nothing_d; rescue NameError => e; $ld = e; end }
    @l = 9
  end
  def l = @l
end
lo = L.new
p lo.l
[$la, $lb, $lc, $ld].each { |e| p [e.class, e.name, e.receiver.l, e.receiver.equal?(lo), e.message] }

class LM
  def initialize
    @m = 1
    f = -> { nothing_here }
    begin; f.call; rescue NameError => e; $lm = e; end
    @m = 4
  end
  def m = @m
end
p LM.new.m, $lm.class, $lm.receiver.m
