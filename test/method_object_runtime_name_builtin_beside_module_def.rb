# A runtime name out of a mixed Array finds the builtin's method, though a
# module nothing includes defines one of the same name.
module Seven
  def each
  end

  def size = 7
end

m = [1, 2].method([:each, 2.5][0])
p m.name
p m.call.to_a
s = [3, 4, 5].method([:size, "x"][0])
p s.call
