class Meta
  def values_at(*keys) = keys
  def dig(*keys) = keys
end
$n = 0
def ks(a)
  $n += 1
  a.map { |x| x }
end
[{ 1 => 2, 3 => 4 }, Meta.new, [5, 6, 7], { "a" => 1 }].each do |r|
  p r.values_at(*ks([1, 0]))
  p r.values_at(0, *ks([1]))
  p r.values_at(*[3].map { |x| x }, 1)
end
p $n
h = [{ 1 => { 2 => 3 } }, Meta.new][ARGV.size]
p h.dig(*[1, 2].map { |x| x })
