class SparseKey
  def hash
    $calls += 1
    7
  end
end

$calls = 0
k = SparseKey.new
h = Hash.new(:missing)
h[k] = 1
h[:old] = 2
h[3] = 3
h.delete(:old)
$calls = 0
copy = h.dup
p $calls, copy.values, copy[:old]
copy[k] = 4
12.times { |i| copy[i] = i }
p copy.values, h.values
p h.merge({:a => 5, :b => 6, :c => 7}).values

a = +"a"
b = +"a"
id = {}.compare_by_identity
id[a] = 1
id[b] = 2
d = id.dup
p d.compare_by_identity?, d[a], d[b], d[+"a"]
