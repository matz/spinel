class Opts < Struct
  def each
    yield :custom
    yield :second
  end

  def bare_first = first
  def bare_map = map { |v| v }
  def bare_include = include?(:custom)
  def bare_count = count
  def bare_find = find { |v| v == :second }
  def bare_sum = map { |v| v.to_s.size }.sum
  def bare_select = select { |v| v == :custom }
  def bare_values_at = values_at(0)
  def bare_to_a = to_a
  def bare_min = min_by { |v| v.to_s }
end

Sub = Opts.new(:a, :b)
s = Sub.new(1, 2)
p s.bare_first, s.bare_map, s.bare_include, s.bare_count, s.bare_find, s.bare_sum
p s.bare_select, s.bare_values_at, s.bare_to_a, s.bare_min

class Plain < Struct.new(:a, :b)
  def mapped = map { |v| v * 10 }
  def firsts = first
  def total = sum
  def has = include?(2)
  def evens = select(&:even?)
end
q = Plain.new(1, 2)
p q.mapped, q.firsts, q.total, q.has, q.evens

p q.each.size, q.each_pair.size
p Struct.new(:x, :y, :z).new(1, 2, 3).each.size
