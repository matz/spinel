# A Range with an end past a fixnum: the methods CRuby computes from the
# ends return without a walk.
b = 1 << 63
def t(name)
  v = yield
  puts "#{name}: #{v.inspect}"
rescue TypeError, RangeError, ArgumentError => e
  puts "#{name}: #{e.class}: #{e.message}"
end

[(0...b), (0..b), (-b...0), (-b..b), (nil..b), (nil...b), (b..), (..-b)].each do |r|
  t("#{r} include?") { [r.include?(1), r.include?(-1), r.include?(b), r.member?(b + 1), r === b] }
  t("#{r} other") { [r.include?(1.5), r.member?(Rational(1, 2)), r.include?("a"), r.member?(nil)] }
end
[(0...b), (0..b), (-b...0), (b..b + 3), (b...b), (b + 3..b), (nil..b), (nil...b), (b..)].each do |r|
  t("#{r} count") { r.count }
  t("#{r} size") { r.size } unless r.begin.nil?
  t("#{r} sum") { [r.sum, r.sum(1)] } if r.begin && r.end
  t("#{r} max") { r.max }
  t("#{r} minmax") { r.minmax } if r.begin && r.end
  t("#{r} max(2)") { r.max(2) }
  t("#{r} last(2)") { r.last(2) }
  t("#{r} min(2)") { r.min(2) } if r.begin
end
t("short") { [(b..b + 3).max(9), (b..b + 3).last(9), (b..b + 3).last(0), (b..b + 2).to_a] }
t("negative") { (b..b + 3).last(-1) }
t("float end") { [(b..b + 3).include?(b.to_f), (1.5..b).include?(2), (1.5..b).include?(1)] }

class K
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = o.is_a?(K) ? v <=> o.v : nil
  def succ = K.new(v + 1)
end
r = K.new(1)..K.new(3)
t("walked") { [r.include?(K.new(2)), r.member?(K.new(9)), r.count, r.max.v, (K.new(1)...K.new(3)).max.v] }
t("walked endless") { (K.new(1)..).include?(K.new(2)) }
t("walked beginless") { (..K.new(2)).member?(K.new(1)) }

class N < Numeric
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = v <=> (o.is_a?(N) ? o.v : o)
end
t("Numeric ends") { [(N.new(1)..N.new(b)).include?(5), (N.new(1)..N.new(5)).member?(N.new(6))] }

class Range
  def cover?(x) = :own
end
t("own cover?") { [(0..b).include?(1), (0..b).member?(1), (0..b) === 1, (0..b).cover?(1)] }
class Range
  def count = :own_count
  def sum = :own_sum
  def max = :own_max
end
t("own methods") { [(0...b).count, (0...b).sum, (0...b).max] }
