class Sub
  include Enumerable
  def each(&block) = [1, 2].each(&block)
end
class Other; def flat_map(s) = 0; end
p Sub.new.flat_map { |x| [x, 0] }
class Sub
  module M; def flat_map(s = false, &block) = 0; end
  include M
  p new.flat_map { |x| [x, 0] }
  def flat_map(...) = super
end
p Sub.new.flat_map { |x| [x, 0] }
class Bag
  include Enumerable
  def each(&block) = [1, 2].each(&block)
end
p Bag.new.map { |x| x * 2 }
class Bag
  module M; def map(s = false, &block) = 0; end
  include M
  p new.map { |x| x * 2 }
  def map(...) = super
end
p Bag.new.map { |x| x * 2 }
