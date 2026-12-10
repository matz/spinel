# A value taken out of what an iterator called with no block answers (to_h,
# Hash[], map, max_by, each_with_object, with_object) is an object of the
# receiver's or of its arguments: a call on it runs its class's method.

class Model
  def initialize(w) = @w = w
  def score(x) = x * @w
end

class A < Model
  def score(x) = x + 100
end

class B < Model
  def score(x) = x + 200
end

class Pair
  def initialize(k, v)
    @k = k
    @v = v
  end

  def to_ary = [@k, @v]
end

def show
  p yield
rescue NoMethodError => e
  puts e.message
end

show { A.new(1).score(1) + B.new(1).score(1) }

# Array#to_h
show { [[1, Model.new(17)]].to_h[1].score(3) }

# Hash[] of pairs
show { Hash[[[2, Model.new(18)]]][2].score(3) }

# zip into to_h
show { [3].zip([Model.new(19)]).to_h[3].score(3) }

# to_h then fetch
show { [[4, Model.new(20)]].to_h.fetch(4).score(3) }

# Hash#to_h
h = {5 => Model.new(21)}
show { h.to_h[5].score(3) }

# Hash[] of a Hash
show { Hash[{6 => Model.new(22)}][6].score(3) }

# to_h values
show { [[7, Model.new(23)]].to_h.values[0].score(3) }

# an object as a key
show { [[Model.new(24), 8]].to_h.keys[0].score(3) }

# to_h each_value
show { s = 0; [[9, Model.new(25)]].to_h.each_value { |m| s += m.score(3) }; s }

# pairs of two classes
show { [[10, A.new(1)], [11, Model.new(26)]].to_h[11].score(3) }

# map with no block
show { [Model.new(27)].map.to_a[0].score(3) }

# max_by with no block
show { [Model.new(29)].max_by.to_a[0].score(3) }

# each_with_object with no block
show { [Model.new(30)].each_with_object([]).to_a[0][0].score(3) }

# the memo each_with_object hands on
show { [1].each_with_object(Model.new(31)).to_a[0][1].score(3) }

# Enumerator#with_object
show { [1].each.with_object(Model.new(32)).to_a[0][1].score(3) }

# to_h of pairs a to_ary gives
show { [Pair.new(12, Model.new(33))].to_h[12].score(3) }
