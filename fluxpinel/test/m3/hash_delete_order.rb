h = {a: 1, b: 2, c: 3, d: 4}
h.delete(:a)
p h.keys, h.values, h.first, h.to_a
h.delete(:c)
p h.merge({e: 5})
h.replace({x: 1, y: 2, z: 3})
h.delete(:y)
p h.keys
p h.transform_keys! { |k| k.to_s }

class DeleteOnMatch
  def ==(other)
    $pairs.delete(:a)
    true
  end
end
$pairs = {a: DeleteOnMatch.new, b: 2}
p $pairs.key(0)
