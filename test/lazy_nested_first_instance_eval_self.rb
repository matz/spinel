class Outer
  def initialize
    @k = 10
    @c = 3
  end
end

class Box
  def initialize
    @c = 1
  end

  def cnt
    1
  end
end

class Inner
  def initialize
    @c = 2
  end

  def cnt
    2
  end
end

class Maker
  @k = 1
  @c = 3

  def self.cnt
    3
  end

  def initialize
    @k = 1
    @c = 3
  end

  def cnt
    3
  end

  def go_ivar
    base = (1..3).lazy.map { |i| i * @k }
    Box.new.instance_eval do
      chain = (1..1).lazy.map { |j| base.first(@c).sum + j }
      Inner.new.instance_eval { chain.to_a }
    end
  end

  def go_method
    base = (1..3).lazy.map { |i| i * @k }
    Box.new.instance_eval do
      chain = (1..1).lazy.map { |j| base.first(cnt).sum + j }
      Inner.new.instance_eval { chain.to_a }
    end
  end

  def go_same_level
    base = (1..3).lazy.map { |i| i * @k }
    chain = (1..1).lazy.map { |j| base.first(@c).sum + j }
    Box.new.instance_eval do
      Inner.new.instance_eval { chain.to_a }
    end
  end

  def go_inner_terminal
    base = (1..3).lazy.map { |i| i * @k }
    Box.new.instance_eval do
      Inner.new.instance_eval { base.first(@c) }
    end
  end

  def go_three_levels
    Outer.new.instance_eval do
      base = (1..3).lazy.map { |i| i * @k }
      Box.new.instance_eval do
        chain = (1..1).lazy.map { |j| base.first(@c).sum + j }
        Inner.new.instance_eval { chain.to_a }
      end
    end
  end

  def self.go_cmethod
    base = (1..3).lazy.map { |i| i * @k }
    Box.new.instance_eval do
      chain = (1..1).lazy.map { |j| base.first(@c).sum + base.first(cnt).sum + j }
      Inner.new.instance_eval { chain.to_a }
    end
  end
end

m = Maker.new
p [:ivar, m.go_ivar]
p [:method, m.go_method]
p [:same_level, m.go_same_level]
p [:inner_terminal, m.go_inner_terminal]
p [:three_levels, m.go_three_levels]
p [:cmethod, Maker.go_cmethod]
