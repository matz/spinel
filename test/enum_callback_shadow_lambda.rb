def lambda
  p :user
  99
end

class Range
  undef each
end

class Items
  def each
    yield 11
  end
end

r = (1..3).map
e = Items.new.to_enum(:each) { 5 }
p :ready, r.size, e.size, e.to_a
p lambda { 1 }
