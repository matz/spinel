class H < Hash
  def dig(*keys) = "H#dig #{keys}"
end
class A < Array
  def dig(*keys) = "A#dig #{keys}"
end
class W < Hash
  def dig(key, *rest)
    v = self[key.to_s]
    rest.empty? || v.nil? ? v : v.dig(*rest)
  end
end

p H.new.dig(:b)
p({a: H.new}.dig(:a, :b))
p([H.new].dig(0, :b))
p({a: A.new}.dig(:a, 0))
p([[A.new]].dig(0, 0, 1, 2))
p({a: {b: 1}}.dig(:a, :b))

w = W.new
w["this"] = W.new
w["this"]["views"] = 1234
p w.dig(:this, :views)
p({x: w}.dig(:x, :this, :views))
