# A Hash subclass whose each, each_key, select and the like call a bare super and yield beside it.
class H < Hash
  def each
    super
    yield [:x, 9]
    self
  end
end
h = H.new
h["a"] = 1
h.each { |k, v| p k, v }
p h.sort_by { |k, v| v }
p h.each_slice(1).to_a, h.inject { |a, b| a + b }, h.map { |k, v| k }
class I < Hash
  def each_pair
    super
    yield [:x, 9]
    self
  end
  def each_key
    super
    yield :kk
  end
  def each_value
    r = super
    yield 100
    r
  end
  def select
    yield :s, 1
    super
  end
end
i = I.new
i["a"] = 1
p i.to_enum(:each_pair).to_a, i.to_enum(:each_key).to_a, i.to_enum(:each_value).to_a
p i.to_enum(:select).to_a
i.each_pair { |k, v| p k, v }
i.each_key { |k| p k }
class J < Hash
  def select
    yield :s, 1
    super
  end
  def reject
    r = super
    yield "z", 5
    r
  end
  def delete_if
    super
    yield :gone, 0
    self
  end
  def each_value
    super
    yield :v
  end
end
j = J.new
j["a"] = 1
j["b"] = 2
p j.select { |k, v| v == 1 }, j.reject { |k, v| v == 1 }
p(j.select { |k| k == "b" })
p(j.each_value { |v| p v })
j.select { |*a| p a }
j.delete_if { |k, v| p [k, v]; v == 2 }
p j, j.class
def m(j) = j.each_value { |v| return v }
p m(j)
j.each_value { |v| break }
p j.each_value { |v| next 3 }
