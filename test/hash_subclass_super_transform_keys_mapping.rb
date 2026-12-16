# A Hash subclass whose transform_keys(!) hands a mapping Hash on to super
class H < Hash
  def transform_keys(hash)
    super(hash)
  end
end
h = H.new
h["a"] = 1
p h.transform_keys({ "a" => :x })
class H2 < Hash
  def transform_keys(hash) = super
end
g = H2.new
g[:a] = 1
p g.transform_keys({ a: :x })
class H3 < Hash
  def transform_keys!(hash)
    super(hash)
  end
end
k = H3.new
k["a"] = 1
k["b"] = 2
k.transform_keys!({ "a" => :x })
p k
class H4 < Hash
  def transform_keys(hash, &b)
    super(hash, &b)
  end
end
m = H4.new
m["a"] = 1
m["b"] = 2
p m.transform_keys({ "a" => :x }) { |q| q.to_s * 2 }
p m.transform_keys({ "a" => :x })
