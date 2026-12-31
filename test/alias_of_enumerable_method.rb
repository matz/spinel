# An alias of an Enumerable method the class or module mixes in, with no def of the name in the program.
class Ls
  include Enumerable
  def initialize(*a) = @a = a
  def each
    @a.each { |x| yield x }
    self
  end
  def inspect = "L"
  alias quiet_max max_by
  alias_method :firsts, :first
  alias walk take_while
  alias seek find_index
  alias pairs each_slice
  alias low min_by
  alias fold inject
  alias idx each_with_index
  def min_by(*a)
    puts "min_by"
    super
  end
end
class Below < Ls
  alias top quiet_max
  alias rows each_cons
  def max_by(*a)
    puts "max_by below"
    super
  end
end
module Twice
  include Enumerable
  alias doubled flat_map
end
class Mod
  include Twice
  def each
    yield 1
    yield 2
  end
end
[Ls.new(3, 1, 2), Below.new(5, 4, 6)].each do |l|
  p l.quiet_max { |x| -x }, l.quiet_max(2) { |x| -x }
  p l.firsts, l.firsts(2)
  p l.walk { |x| x > 2 }, l.seek(1), l.seek { |x| x < 5 }
  l.pairs(2) { |x| p x }
  p l.pairs(2).to_a, l.quiet_max.each { |x| -x }, l.walk.each { |x| x > 2 }
  p l.low { |x| -x }, l.low.each { |x| x }
  p l.fold(:+), l.fold(10) { |a, x| a + x }
  p l.idx.to_a, l.idx.map { |x, i| x * i }
  p l.send(:quiet_max) { |x| x }, l.respond_to?(:walk), l.method(:walk).owner
end
b = Below.new(1, 2, 3)
p b.top { |x| x }, b.rows(2).to_a
p Mod.new.doubled { |x| [x, x] }
begin
  b.rows
rescue ArgumentError => e
  puts e.message
end
module Twice
  include Enumerable
  alias doubled flat_map
  def map(*) = [:map]
  alias mapped map
  private alias_method :hidden, :max_by
end
module Loud
  def sort_by = [:loud]
end
class Mod
  include Twice
  include Loud
  def each
    yield 1
    yield 2
  end
  alias order sort_by
  def flat_map = 0
end
m = Mod.new
p m.doubled { |x| [x, x] }, m.mapped, m.order, m.flat_map
begin
  m.hidden { |x| x }
rescue NoMethodError => e
  puts e.message.sub(/ of .*| for .*/, "")
end
class Late
  def each
    yield 4
  end
  include Enumerable
  alias y tally
end
p Late.new.y
module Comparable2
  include Comparable
  alias within between?
end
class N
  include Comparable2
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = v <=> o.v
  alias held clamp
end
p N.new(2).within(N.new(1), N.new(3)), N.new(5).held(N.new(1), N.new(3)).v
