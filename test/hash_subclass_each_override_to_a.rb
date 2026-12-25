class MyH < Hash
  def each; yield :e, :v; end
end
h = MyH.new
h["a"] = 1
p h.to_a
p h.map { |k, v| [k, v] }
