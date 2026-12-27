# A class method named compact, uniq, flatten or sort answers a Class
# value alone: an Array, a Hash or another value read out of an instance
# variable of several kinds is answered by its own class's method.
class PcbReg
  def self.compact = :compact
  def self.uniq = :uniq
  def self.flatten = :flatten
  def self.sort = :sort
end

class PcbHolder
  attr_accessor :value
  def initialize(value) = @value = value
end

def try(m)
  yield
rescue NoMethodError
  "no #{m}"
end

[PcbReg, [3, nil, 3, 1], [[1, [2]], nil], { "a" => nil, "b" => 1 }, "s", nil].each do |v|
  h = PcbHolder.new(v)
  p try(:compact) { h.value.compact }
  p try(:uniq) { h.value.uniq }
  p try(:flatten) { h.value.flatten }
  p try(:flatten1) { h.value.flatten(1) } unless v == PcbReg
end

def list(h) = h.value.map { |k, v| v.nil? ? nil : " #{k}=\"#{v}\"" }.compact.sort.join

p list(PcbHolder.new({ "b" => 2, "a" => 1, "c" => nil }))
p list(PcbHolder.new([["z", 3], ["y", nil]]))
