# A delegator hands the block of its call on, whatever the method is named: not for `each` alone.
require "forwardable"
class Worker
  def run(n) = yield(n) + 1
  def opt(n = 1, &b) = b ? b.call(n) : -n
end
class Team
  extend Forwardable
  include Enumerable
  def_delegators :@list, :min, :max, :map, :each, :inject, :count, :size, :sort, :index
  def_delegators :@table, :fetch, :delete, :to_h
  def_delegators :@worker, :run, :opt
  def_delegator :@list, :minmax, :ends
  alias low min
  def initialize
    @list = [3, 1, 2]
    @table = { a: 1, b: 2 }
    @worker = Worker.new
  end
  def least(n, &b) = min(n, &b)
end
t = Team.new
p(t.least(2) { |x, y| y <=> x }, t.least(2))
p(t.min { |x, y| y <=> x }, t.min, t.low(1) { |x, y| y <=> x })
p(t.max(2) { |x, y| y <=> x }, t.ends { |x, y| y <=> x }, t.ends)
p(t.map { |x| x + 1 }, t.map(&:to_s), t.inject(2) { |x, y| x * y }, t.inject(:+))
p(t.count { |x| x > 1 }, t.count, t.size, t.sort { |x, y| y <=> x }, t.index { |x| x == 2 }, t.index(1))
p(t.fetch(:z) { |k| [k] }, t.fetch(:a), t.delete(:q) { |k| 7 }, t.to_h { |k, v| [v, k] })
p(t.run(3) { |x| x * 10 }, t.opt(2) { |x| x * 10 }, t.opt, t.opt(5))
begin
  t.run(1)
rescue LocalJumpError
  puts "no block"
end
p(t.map { |x| break x if x < 3 })

# The block reaches the delegator by a send, a Method, a super and another delegator too.
class Few
  extend Forwardable
  def_delegators :@list, :first, :sum, :select, :reject
  def initialize = @list = [3, 1, 2]
end
class Fewer < Few
  def sum(n, &b) = super
end
class Outer
  extend Forwardable
  def_delegator :@few, :reject, :without
  def initialize = @few = Few.new
end
p(Few.new.send(:select) { |x| x > 1 })
p(Fewer.new.sum(1) { |x| x * 2 })
p(Outer.new.without { |x| x > 1 })
p Few.new.first, Few.new.first(2)
