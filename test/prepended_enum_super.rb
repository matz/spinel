module AryEnum
  def find(*a, &b) = [:find, super]
  def detect(*a, &b) = [:detect, super(*a, &b)]
  def min_by(*a, &b) = [:min_by, super]
  def max_by(*a, &b) = [:max_by, super(*a, &b)]
  def group_by(*a, &b) = [:group_by, super]
  def partition(*a, &b) = [:partition, super(*a, &b)]
  def each_slice(*a, &b) = [:each_slice, super]
  def each_with_object(*a, &b) = [:each_with_object, super(*a, &b)]
end

module HashEnum
  def find(*a, &b) = [:find, super]
  def detect(*a, &b) = [:detect, super(*a, &b)]
  def min_by(*a, &b) = [:min_by, super]
  def max_by(*a, &b) = [:max_by, super(*a, &b)]
  def group_by(*a, &b) = [:group_by, super]
  def partition(*a, &b) = [:partition, super(*a, &b)]
  def each_slice(*a, &b) = [:each_slice, super]
  def each_with_object(*a, &b) = [:each_with_object, super(*a, &b)]
  def each_pair(*a, &b) = [:each_pair, super]
end

class Array; prepend AryEnum; end
class Hash; prepend HashEnum; end

def shown(r)
  r.is_a?(Array) && r[1].respond_to?(:next) && !r[1].is_a?(Array) ? [r[0], :enumerator] : r
end

ary = [3, 1, 2]
p ary.find { |v| v < 3 }
p ary.detect { |v| v > 5 }
p ary.min_by { |v| -v }
p ary.max_by { |v| -v }
p ary.group_by { |v| v.odd? }
p ary.partition { |v| v > 1 }
p ary.each_slice(2) { |s| p s }
p ary.each_with_object([]) { |v, m| m << v * 2 }
p shown(ary.find)
p shown(ary.group_by)
p shown(ary.each_slice(2))

h = { 1 => 2, 3 => 4 }
p h.find { |k, v| v > 2 }
p h.detect { |k, v| v > 5 }
p h.min_by { |k, v| -v }
p h.max_by { |k, v| -v }
p h.group_by { |k, v| v > 2 }
p h.partition { |k, v| v > 2 }
p h.each_slice(1) { |s| p s }
p h.each_with_object({}) { |(k, v), m| m[v] = k }
p h.each_pair { |k, v| p [k, v] }
p shown(h.find)
p shown(h.partition)
p shown(h.each_pair)
