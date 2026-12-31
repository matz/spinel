# an object calls Enumerable's method ahead of the extend that gives it one of
# its own, whose super is Enumerable's
class Many
  include Enumerable
  def each(&block)
    [1, 2].each(&block)
    self
  end
end

def show
  r = yield
  p r.is_a?(Many) ? :self : r
end

module Late
  def map(*) = super
  def flat_map = super
  def min_by(n = nil, &b) = super()
  def each_with_index = super { |x| yield x }
  def group_by(&b) = super(&b)
end

m = Many.new
2.times do |i|
  m.extend(Late) if i == 1
  show { m.map { |x| x + 1 } }
  show { m.map.to_a }
  show { m.map.each { |x| x + 1 } }
  show { m.flat_map { |x| [x, 0] } }
  show { m.flat_map.to_a }
  show { m.min_by { |x| -x } }
  show { m.min_by.to_a }
  show { m.each_with_index { |x, k| [x, k] } }
  show { m.group_by { |x| x.odd? } }
  show { m.group_by.to_a }
end
