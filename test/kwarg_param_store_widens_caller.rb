# A store through a keyword parameter goes into the caller's own Array or
# Hash: a value of another kind widens the caller's where it is built
def f(items:) = items << :x
p f(items: [3])
def g(items: []) = items << "s"
p g(items: [4])
def h(opts:) = opts["k"] = 1
o = { a: 2 }
h(opts: o)
p o
Parcel = Data.define(:items) do
  def initialize(items:)
    items << :new
  end
end
p Parcel[[3]].items
P = Struct.new(:items, keyword_init: true) do
  def initialize(items:)
    items << :new
  end
end
p P.new(items: [3])
