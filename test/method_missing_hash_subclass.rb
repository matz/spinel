class H < Hash
  def method_missing(n, *a) = "MM:#{n}"
end
h = H.new
p h.keys
h.store(1, 2)
p h.size
p h.fetch(1)
