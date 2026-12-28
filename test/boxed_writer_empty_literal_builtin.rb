# A boxed receiver's `h.default = []` beside a program's `attr_accessor
# :default`: the writer's dispatch had the attribute's arm and no Hash arm,
# since a bare `[]` or `{}` (untyped until something is put in it) kept the
# builtin writer out, so a Hash raised NoMethodError
# (minitest's StatisticsReporter#report: `aggregate.default = []`).
class Spec
  attr_accessor :default
end

class Bag
  include Enumerable
  def initialize(*xs) = @xs = xs
  def each(&b) = @xs.each(&b)
end

class Stat
  attr_accessor :results
  def initialize(r) = self.results = r

  def report
    aggregate = results.group_by { |r| r.class }
    aggregate.default = []
    aggregate[Float].size + aggregate[Integer].size
  end

  def keyed
    h = results.group_by { |r| r.class }
    h.default = {}
    h[Float]
  end

  def answered
    h = results.group_by { |r| r.class }
    v = (h.default = [])
    [v, h[Float]]
  end
end

p Stat.new([1, 2, "a"]).report
p Stat.new(Bag.new(3, "b")).report
p Stat.new([1]).keyed
p Stat.new(Bag.new(1)).answered
s = Spec.new
s.default = 5
p s.default
