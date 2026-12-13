class H < Hash
  def transform_keys(map = :none, &blk) = [:mine, map]
  def transform_keys!(&blk) = :mine!
  def transform_values!(&blk) = :mine!
end
h = H.new
p h.transform_keys({a: :b})
p h.transform_keys! { |k| k }
p h.transform_values! { |v| v }

# a plain Hash in the same program keeps Hash's own
g = {a: 1, b: 2}
p g.transform_keys({a: :x})
g.transform_keys! { |k| k.to_s }
p g
g.transform_values! { |v| v * 10 }
p g
alias_of_g = g
g.transform_keys!({"a" => "z"})
p alias_of_g

# a class that copies itself and replaces, as HashWithIndifferentAccess does
class I < Hash
  def transform_keys!
    copy = I.new
    each { |k, v| copy[yield(k)] = v }
    replace(copy)
  end
end
i = I.new
i[:a] = 1
i.transform_keys! { |k| k.to_s }
p i, i.class

# a Hash's own bang form with a block that breaks, beside the class's:
# transform_values! answers the break's value, and transform_keys! through
# a parameter still changes the caller's Hash when no break is taken
j = { a: 1, b: 2 }
p(j.transform_values! { |v| break :stop if v == 2; v * 10 })
p j
def keys_s(x) = x.transform_keys! { |k| break :brk if k == :c; k.to_s }
q = { a: 1, b: 2 }
p keys_s(q), q
