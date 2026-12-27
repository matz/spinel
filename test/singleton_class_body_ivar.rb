# An ivar in a `class << self` body is the singleton class's own.
class C
  class << self
    @v = 1
    p @v
    @v += 1
    p @v, instance_variable_get(:@v)
    @a ||= []
    @a << 2
    p @a
    @h = {}
    @h[:k] = @v
    p @h, defined?(@h), defined?(@nope), @nope
    def m = @v
  end
  @v = 10
  p @v
end
p C.m
module M
  class << self
    @x, @y = 3, 4
    p @x + @y
    [1, 2].each { |i| @x += i }
    p @x
  end
  p @x
end
class C
  class << self
    define_method(:dm) { @v }
    @v = "sg"
    @n ||= 1
    @n &&= @n + 1
    l = -> { @n += 1 }
    l.call
    p @v, @n, defined?(@v), defined?(@zz)
    instance_variable_set(:@w, [@n])
    p @w
  end
  @v = "cls"
end
class C
  class << self
    p @v
  end
end
p C.dm
module Out
  class In
    class << self
      @a = 1.5
      p @a * 2
    end
    @a = :in
    p @a
  end
end
class Top; end
class << Top
  @t = "t"
  p @t
end

# a nested singleton body and `A__B` do not share a slot with the outer body or `A::B`
class Nest
  class << self
    @v = 1
    class << self
      @v = 7
    end
    p @v
  end
end
module Ab; class Cd; class << self; @v = 1; end; end; end
module Ab__Cd; class << self; p @v; end; end
