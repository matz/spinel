# A missing [] on a boxed value holds in #args the key as given.
class NoIndex; end
def key_args
  yield
rescue NoMethodError => e
  p e.args, e.name
end
none = [$stdout, NoIndex, String, NoIndex.new, 1.5, nil, 1..2]
keys = [0, "k", :k, [1], nil]
none.each do |x|
  keys.each { |k| key_args { p x[k] } }
  key_args { p x[0] }
  key_args { p x["k"] }
  key_args { p x[:k] }
  key_args { p x[0, 1] }
end
