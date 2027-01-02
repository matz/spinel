# spinel: share
# An `Object#==` returning Integer or nil must not raise TypeError when
# comparing Struct, Data, or Exception elements read from arrays.

class Object
  def ==(o)
    o.nil? ? 7 : nil
  end
end

C = Struct.new(:a)
D = Data.define(:a)
class E < StandardError; end

def go_struct(f, g)
  xs = [f ? C.new(1) : nil]
  ys = [g ? C.new(1) : nil]
  p [xs[0] == ys[0], xs[0] != ys[0], xs[0] == nil, xs[0] != nil, xs[0] === ys[0]]
end

def go_data(f, g)
  xs = [f ? D.new(a: 1) : nil]
  ys = [g ? D.new(a: 1) : nil]
  p [xs[0] == ys[0], xs[0] != ys[0], xs[0] === ys[0]]
end

def go_exc(f, g)
  xs = [f ? E.new("m") : nil]
  ys = [g ? E.new("m") : nil]
  p [xs[0] == ys[0], xs[0] != ys[0], xs[0] === ys[0]]
end

go_struct(true, false)
go_struct(true, true)
go_data(true, false)
go_data(true, true)
go_exc(true, false)
go_exc(true, true)
