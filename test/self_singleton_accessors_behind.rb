# ...and what an object answers that the statement has not run on: its class method of the name, or method_missing.
class M
  def method_missing(n, *a) = [:mm, n, a]
  def respond_to_missing?(n, p) = n == :x
  def on
    class << self; attr_accessor :x, :y; end
    self
  end
end
m = M.new
p m.x, (m.x = 3), m.send(:x=, 4), m.respond_to?(:x), m.respond_to?(:y)
m.on
p m.x, (m.x = 3), m.x, m.y, m.respond_to?(:y)
class Own
  def x = :own
  def x=(v)
    @z = v
  end
  def on(f)
    class << self; attr_accessor :x; end if f
    self.x = 7
    [x, @x, @z]
  end
end
p Own.new.on(false), Own.new.on(true)
class Low < Own
  def x = [:low, super]
end
p Low.new.on(false), Low.new.on(true), Low.new.x
class Vis
  def on
    class << self
      private
      attr_accessor :a
      public
      attr_reader :b
      protected attr_reader :c
      private attr_accessor(:d)
      private def e = 1
    end
  end
end
v = Vis.new; v.on

class Cp
  def on
    class << self; attr_accessor :x; end
    self.x = 7
    x
  end
end
s = Cp.new; s.on
d = s.dup; c = s.clone
a = [s, 1]
e = a[ARGV.size].dup; f = a[ARGV.size].clone
begin; p e.x; rescue NoMethodError => z; p z.message; end
begin; p d.x; rescue NoMethodError => z; p z.message; end
p c.x, f.x
