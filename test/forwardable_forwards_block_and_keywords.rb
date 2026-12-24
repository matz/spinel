# A def_delegator(s) forward hands on the block and the keywords of its call,
# as Forwardable's `def name(...)` does, whatever the name.
require "forwardable"
class Target
  def pair(a, b: 1) = [a, b]
  def twice = [yield(2), yield(3)]
  def all(*a, **k, &b) = [a, k, b&.call]
  def with_default(a, b = {}) = [a, b]
end
class Queue2
  extend Forwardable
  def_delegators :@a, :map, :sum, :push, :<<, :first, :size, :[], :find, :to_h, :sort_by
  def_delegator :@a, :select, :pick
  def_delegator :@a, :join, :text
  def_delegators :target, :pair, :twice, :all, :with_default
  def_delegator :target, :pair, :couple
  def initialize(*a) = @a = a
  def target = Target.new
end
class Loud < Queue2
  def map = super.push(:loud)
  def pair(a, b: 5) = super
end
q = Queue2.new(1, 2, 3)
p q.map { |x| x * 2 }, q.map(&:to_s)
half = proc { |x| x / 2.0 }
p q.map(&half), q.map.class
p q.sum, q.sum(10), q.sum { |x| x * x }
p q.pick(&:odd?), q.pick { |x| x > 1 }
p q.find { |x| x > 1 }, q.sort_by { |x| -x }, q.to_h { |x| [x, x.to_s] }
p q.first, q.first(2), q[0], q[0, 2], q.text("-"), q.size
q << 6 << 7
p q.push(8, 9).size, q.size
p q.pair(1), q.pair(1, b: 5), q.couple(2, b: 3), q.twice { |x| x + 1 }
opts = { y: 2 }
p q.all(1, *[2], z: 1, **opts) { 5 }, q.all, q.all(opts), q.with_default(1, z: 3)
p q.send(:pair, 1, b: 7), q.public_send(:map) { |x| x + 1 }.first
l = Loud.new(4, 5)
p l.map { |x| x + 1 }, l.pair(1), l.pair(1, b: 2)
begin
  q.twice
rescue LocalJumpError => e
  puts e.message
end
begin
  q.pair(1, c: 2)
rescue ArgumentError => e
  puts e.message
end
