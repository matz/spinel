# reduce / inject with a Symbol naming a method (`reduce({}, :merge)`) on a
# boxed receiver, in a program where a class defines its own reduce or
# inject: the class's values get the Symbol as an argument, as CRuby passes
# it, and every other value folds pairwise through the named method. The
# call kept the Symbol form for all of them, so a builtin receiver's fold
# was boxed again as the seed's Hash and the C did not compile.

class Widget
  def reduce(x)
    x
  end
end

def merged(list)
  list.reduce({}, :merge)
end

items = [[{ a: 1 }, { b: 2 }], Widget.new]
p merged(items[0])

# an owner nested in a module, a variadic owner, and the seedless form
module Outer
  class Gizmo
    def reduce(*args)
      args.inspect
    end
  end
end

def merged2(list)
  list.reduce({}, :merge)
end

def unioned(list)
  list.reduce(:union)
end

rows = [[{ a: 1 }, { c: 3 }], Outer::Gizmo.new, [[1], [2, 3], [3]]]
p merged2(rows[0])
p merged2(rows[1])
p unioned(rows[2])
p unioned(rows[1])

# inject owned through an included module
module Folds
  def inject(*args)
    "folds #{args.size}"
  end
end

class Box
  include Folds
end

def injected(list)
  list.inject([], :concat)
end

p injected([[1], [2, 3]])
p injected(Box.new)
