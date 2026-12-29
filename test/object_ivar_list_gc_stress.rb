# spinel: gc-stress
# Receiver rooting in instance_variables for nullable, tracked, and value-type classes.

class OneIvar
  def initialize(flag)
    @x = "hello" if flag
  end
  def bump = (@x = "world")
end

class TrackedIvar
  def initialize(flag)
    @a = nil if flag
    @b = 1 unless flag
  end
  def touch = (@a = 2)
end

class ValNull
  def initialize(flag)
    @v = "hi" if flag
  end
  def v = @v
end

class ValPair
  def initialize(a, b)
    @a = a
    @b = b
  end
  def a = @a
  def b = @b
end

10.times { |i| p [:one, i, OneIvar.new(i.even?).instance_variables] }
6.times { |i| p [:tracked, i, TrackedIvar.new(i.even?).instance_variables] }
6.times { |i| p [:val_null, i, ValNull.new(i.even?).instance_variables] }
4.times { |i| p [:val_pair, i, ValPair.new(i, i + 1).instance_variables] }
