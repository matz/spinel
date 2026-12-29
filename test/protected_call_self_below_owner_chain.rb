# Chained calls of a subclass's protected method from a superclass's method
# stage each compound receiver once (linear generated C for long plain and
# yielding chains), and preserve receiver and argument evaluation order on
# both permitted and refused paths.
class Base
  def initialize
    @n = 0
  end

  def bump
    @n += 1
  end

  def count
    @n
  end

  def chain20(o)
    o.kid.kid.kid.kid.kid.kid.kid.kid.kid.kid.kid.kid.kid.kid.kid.kid.kid.kid.kid.kid
  end

  def ychain12(o)
    o.ykid { |v| v }.ykid { |v| v }.ykid { |v| v }.ykid { |v| v }
      .ykid { |v| v }.ykid { |v| v }.ykid { |v| v }.ykid { |v| v }
      .ykid { |v| v }.ykid { |v| v }.ykid { |v| v }.ykid { |v| v }
  end

  def step_chain(o)
    o.step(bump).step(bump).step(bump)
  end
end

class Lazy < Base
  def initialize(tag = 0)
    super()
    @tag = tag
  end

  def tag
    @tag
  end

  protected

  def kid
    self
  end

  def ykid
    yield(self)
  end

  def step(v)
    Lazy.new(@tag * 10 + v)
  end
end

[Base.new, Lazy.new].each do |s|
  r = begin
    s.chain20(Lazy.new(7)).tag
  rescue NoMethodError => e
    [e.class, e.message]
  end
  puts "chain20 #{s.class}: #{r.inspect}"
end

[Base.new, Lazy.new].each do |s|
  r = begin
    s.ychain12(Lazy.new(8)).tag
  rescue NoMethodError => e
    [e.class, e.message]
  end
  puts "ychain12 #{s.class}: #{r.inspect}"
end

[Base.new, Lazy.new].each do |s|
  r = begin
    s.step_chain(Lazy.new).tag
  rescue NoMethodError => e
    [e.class, e.args]
  end
  puts "step #{s.class}: #{r.inspect} count=#{s.count}"
end
