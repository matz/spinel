# An explicit-receiver send of a Kernel function read from a table keeps its Kernel arm when the program has a
# blank slate and a self send of the same table makes the receiver a boxed value.
class C
  def table = [:puts, :format]
  def run(o)
    names = table
    o.send(names[0], "hi")
    send(names[0], "self")
  end
end
class O; end
C.new.run(O.new)
class KB < BasicObject
end
