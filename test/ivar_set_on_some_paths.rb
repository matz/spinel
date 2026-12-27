# An instance variable initialize assigns on some paths alone is nil after
# the others, whatever type its values have: a Range, Rational, Complex or
# true/false one read as 0..0, (0/0), (0+0i) or false.
class Opt
  attr_reader :range, :floats, :ratio, :complex, :flag
  def initialize(on)
    @range = 1..2 if on
    @floats = 1.5..2.5 if on
    @ratio = 3r if on
    @complex = 2i if on
    @flag = true if on
  end
end
o = Opt.new(false)
p o.range, o.floats, o.ratio, o.complex, o.flag
p o.range.nil?, o.flag.nil?, o.flag == false, (o.ratio || 1r)
o = Opt.new(true)
p o.range, o.floats, o.ratio, o.complex, o.flag
p o.range.sum, o.ratio + 1

# an early return
class Early
  attr_reader :span
  def initialize(n)
    return if n < 0
    @span = 0..n
  end
end
p Early.new(-1).span, Early.new(3).span

# one arm of a case, a block that may not run, a method initialize calls
class Arms
  attr_reader :a, :b, :c
  def initialize(k, list)
    case k
    when 1 then @a = 1..k
    when 2 then nil
    end
    list.each { |x| @b = x..9 }
    setup(k)
  end

  def setup(k)
    @c = false unless k == 2
  end
end
x = Arms.new(2, [])
p x.a, x.b, x.c
x = Arms.new(1, [4])
p x.a, x.b, x.c

# a subclass whose initialize does not call super
class Base
  attr_reader :r
  def initialize = @r = 1..5
end
class Sub < Base
  def initialize; end
end
class Sup < Base
  def initialize = super
end
p Base.new.r, Sub.new.r, Sup.new.r

# assigned on every path: both arms, an arm that raises, a rescue
class Every
  attr_reader :a, :b, :c
  def initialize(k)
    if k then @a = true else @a = false end
    raise ArgumentError, "no" if k == 0
    @b = 1..2
    begin
      @c = Integer(k.to_s) > 5
    rescue ArgumentError
      @c = false
    end
  end
end
e = Every.new(nil)
p e.a, e.b, e.c
e = Every.new(7)
p e.a, e.b, e.c

# a return ahead of a handler's raise, or inside the value assigned
class Quiet
  attr_reader :list, :span, :flag, :a, :b
  def initialize(text, quiet)
    begin
      Integer(text)
      @list = [1]
      @span = 1..1
    rescue ArgumentError
      return if quiet
      raise
    end
    @flag = (return if quiet; true)
    @a, @b = (return if text == "2"; [2..3, false])
  end
end
q = Quiet.new("bad", true)
p q.list, q.span, q.flag, q.a, q.b
begin
  Quiet.new("bad", false)
rescue ArgumentError => e
  puts e.message
end
q = Quiet.new("1", true)
p q.list, q.span, q.flag, q.a, q.b
q = Quiet.new("2", false)
p q.list, q.flag, q.a, q.b
q = Quiet.new("3", false)
p q.list, q.flag, q.a, q.b

class Handler
  attr_reader :items
  def initialize(text, ignore)
    Integer(text)
    @items = [1]
  rescue ArgumentError
    @items = (return if ignore; [2])
  end
end
p Handler.new("bad", true).items, Handler.new("bad", false).items, Handler.new("1", true).items
p Handler.new("bad", true).items.nil?

# a return in a condition, a case's subject or value, or an argument
class Ahead
  attr_reader :a, :b, :c, :d
  def initialize(k)
    if (return if k == 0; true) then @a = 1..2 else @a = 1..3 end
    case (return if k == 1; k)
    when 2 then @b = 2r
    else @b = 3r
    end
    case k
    when (return if k == 2; 3) then @c = true
    else @c = false
    end
    set((return if k == 3; k))
  end

  def set(k) = @d = k..9
end
5.times do |k|
  x = Ahead.new(k)
  p [x.a, x.b, x.c, x.d]
end

# a return in the class a rescue names
class Named
  attr_reader :v
  def initialize(text, quiet)
    begin
      Integer(text)
      @v = 1..1
    rescue (return if quiet; ArgumentError)
      @v = 2..2
    end
  end
end
p Named.new("bad", true).v, Named.new("bad", false).v, Named.new("1", true).v
