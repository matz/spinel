a = +"same"
b = +"same"
h = Hash.new(:missing).compare_by_identity
h[a] = nil
h[b] = 2
[h.select { true }, h.filter { true }, h.reject { false }, h.transform_values { |v| v }].each do |copy|
  p copy.compare_by_identity?, copy.size, copy[a], copy[b], copy[+"same"], copy.default
end
p h.transform_keys { |k| k }.compare_by_identity?

key = [1]
h = {key => 1, :other => nil}
key << 2
[h.select { |k, _| k != :other }, h.reject { |k, _| k == :other }, h.transform_values { |v| v }].each do |copy|
  p copy.to_a, copy.key?(key), copy.rehash.key?(key)
end

class Key
  attr_reader :calls
  def initialize = @calls = 0
  def hash = (@calls += 1; 7)
end
k = Key.new
h = {k => 1, :second => 2}
before = k.calls
h.select { true }
h.reject { false }
h.transform_values { |v| [v] }
p k.calls - before

many = Hash.new { |hash, key| hash[key] = :missing }
200.times { |i| many[i] = i.even? ? nil : i }
few = many.select { |i, _| i % 50 == 0 }
few[1] = :new
few.delete(50)
p few.to_a, few.default_proc, few[99]
p many.reject { true }, many.size
p many.transform_values { |v| [v] }.values.first(3)
p many.select { break :done }
