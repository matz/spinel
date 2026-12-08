# Regression coverage for node_is_empty_hash_producer across chained, cyclic,
# multi-assigned, and conditionally-assigned empty-hash locals.

h0 = Hash.new(0)
h1 = h0
$vo_eh_g1 = h1
$vo_eh_g1["a"] = 5
p $vo_eh_g1["a"]
p $vo_eh_g1["missing"]

if false
  ca = cb
  cb = ca
  $vo_eh_cyc = ca
end

h2 = {}
h2, _ = [{ "k" => 7 }, 1]
$vo_eh_g2 = h2
p $vo_eh_g2["k"]

def maybe_empty(flag)
  if flag
    hm = {}
  end
  $vo_eh_g3 = hm
  $vo_eh_g3.nil?
end

p maybe_empty(false)
p maybe_empty(true)
