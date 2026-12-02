# A block whose tail is Array#insert / unshift / prepend with a splat answers the Array
def fz
  yield
rescue FrozenError => e
end
ints = [6].freeze
strs = ["a"].freeze
none = []
p fz { ints.concat(none, []) }
p fz { strs.insert(0, *none) }
p fz { strs.unshift(*none) }
p fz { strs.prepend(*none) }
p fz { ints.flatten! }
a = ["x"]
p fz { a.insert(1, *["y"]) }
p fz { a.unshift(*["w"]) }
p fz { a.prepend(*["v"]) }
p a
