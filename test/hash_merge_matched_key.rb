# The result goes to the matched slot. Hashing or comparing again here
# could run arbitrary Ruby after the conflict block has returned.
class MergeKey
  def hash
    if $done
      p :rehash
      $dst.freeze
    end
    1
  end
  def eql?(other)
    p :compared_again if $done
    true
  end
end

key = MergeKey.new
$done = false
$dst = {key => 1}
$dst.update({MergeKey.new => 2}) { $done = true; 3 }
$done = false
p $dst[key], $dst.frozen?

resolver = proc { |_, old, value| $done = true; old + value }
$dst.update(*[{MergeKey.new => 4}], &resolver)
$done = false
p $dst[key], $dst.frozen?

# A held Proc on a homogeneous input still handles every conflict.
h = {1 => 2}
plus = ->(k, old, value) { p k; old + value }
p h.merge({1 => 3}, &plus), h
p h.update({1 => 3}, &plus), h
