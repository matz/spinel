# define_method in a class method, given a Proc the caller made under
# another self: the method runs the Proc on its receiver.
class Maker
  def initialize(n) = @n = n
  def n = @n
  def self.scaled(k) = lambda { |x, y: 0| n * k + x + y }
  def self.pair = proc { |a, b| [n, a, b] }
end

class Made < Maker
  def self.setup(nm, pr)
    define_method(:x, pr)
    nm
  end

  def self.setup2(pr)
    define_method(:z, pr)
    :done
  end

  def self.by_block(&blk) = define_method(:w, &blk)
  by_block(&Maker.scaled(1))
end

p Made.setup(:x, Maker.scaled(2))
p Made.new(5).x(1), Made.new(5).x(1, y: 3)
p Made.setup2(Maker.pair)
p Made.new(4).z(1, 2)
begin
  Made.new(4).z(1)
rescue ArgumentError => e
  p e.message
end
p Made.new(5).w(1)
