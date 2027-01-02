# A lambda or proc in a block given to super reads the block's parameter, and &:sym takes each count a yield nested
# in another yield's arguments passes.
class Base
  def pick = yield(2)
  def each_pair_of = [yield(1, "a"), yield(2, "b")]
  def thrice = (1..3).map { |i| yield("s#{i}") }
  def self.make = yield([1, 2])
end

class Own < Base
  def pick
    super { |x| -> { x }.call }
  end

  def each_pair_of
    super() { |x, y| proc { [y, x] }.call }
  end

  def thrice
    kept = []
    super { |x| kept << -> { x } }
    kept.map(&:call)
  end

  def self.make
    x = 9
    r = super { |x| -> { -> { x }.call }.call }
    [x, r]
  end
end

p Own.new.pick, Own.new.each_pair_of, Own.new.thrice, Own.make

class IndexError
  def pick = yield(2.5)
  def nested
    yield([], 1)
    yield(yield([], 1, 2, 3, 4, 5))
  end
  def deeper = yield(yield(yield([], 1), 2, 3), 4, 5, 6)
end

class Far < IndexError
  def pick
    super do |x|
      up = -> { x += 1 }
      up.call
      x
    end
  end
end

p Far.new.pick
p IndexError.new.nested(&:push), Far.new.nested(&:push), IndexError.new.deeper(&:push)
