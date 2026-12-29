# A statement-form yielding call to a subclass's protected method with
# keyword arguments evaluates each keyword argument once before raising
# NoMethodError when self is an instance of the superclass, and once when
# self is an instance of the subclass.
class Base
  def initialize
    @n = 0
    @log = []
  end

  def bump
    @n += 1
    @log << [:bump, @n]
    @n
  end

  def make_o
    @log << :make
    Lazy.new
  end

  def state
    [@n, @log]
  end

  def run_stmt(o)
    o.items(x: bump, y: bump) { |v| @log << [:yield, v] }
    nil
  end

  def run_expr(o)
    o.items(x: bump, y: bump) { |v| v * 10 }
  end

  def run_make_stmt
    make_o.items(x: bump, y: bump) { |v| @log << [:yield, v] }
    nil
  end

  def run_poly(o)
    o.items(x: bump, y: bump) { |v| @log << [:yield, v] }
    nil
  end
end

class Lazy < Base
  protected

  def items(x:, y:)
    yield(x + y)
  end
end

class Pub
  def items(x:, y:)
    yield(x * 10 + y)
  end
end

[Base.new, Lazy.new].each do |s|
  r = begin
    s.run_stmt(Lazy.new)
    :ok
  rescue NoMethodError => e
    [e.class, e.args]
  end
  puts "stmt #{s.class}: #{r.inspect} state=#{s.state.inspect}"
end

[Base.new, Lazy.new].each do |s|
  r = begin
    s.run_expr(Lazy.new)
  rescue NoMethodError => e
    [e.class, e.args]
  end
  puts "expr #{s.class}: #{r.inspect} state=#{s.state.inspect}"
end

[Base.new, Lazy.new].each do |s|
  r = begin
    s.run_make_stmt
    :ok
  rescue NoMethodError => e
    [e.class, e.args]
  end
  puts "make_stmt #{s.class}: #{r.inspect} state=#{s.state.inspect}"
end

[Base.new, Lazy.new].each do |s|
  [Lazy.new, Pub.new].each do |o|
    r = begin
      s.run_poly(o)
      :ok
    rescue NoMethodError => e
      [e.class, e.args]
    end
    puts "poly #{s.class} #{o.class}: #{r.inspect} state=#{s.state.inspect}"
  end
end
