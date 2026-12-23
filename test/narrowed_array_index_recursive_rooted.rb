# spinel: gc-stress
# A method that recurs on the elements of an Array it narrowed a boxed
# argument to, each index an expression that allocates: the copy the
# narrowed read makes stays rooted while the index is built.
class Pair
  def self.new(x)
    return x unless x.is_a?(Array)
    [(Object.new; new(("x".dup; x[(Object.new; 0)]))), ("x".dup; new(("x".dup; x[("x".dup; 1)])))]
  end
end
p (Object.new; Pair.new(("x".dup; [(Object.new; 1), (Object.new; [(Object.new; 2), (Object.new; 3)])])))

class Interp
  def eval(node)
    if node.is_a?(Array)
      eval(("x".dup; node[("x".dup; 0)])) + ("x".dup; eval((Object.new; node[(Object.new; 1)])))
    else
      node * ("x".dup; 2)
    end
  end
end
p Interp.new.eval(("x".dup; [("x".dup; [("x".dup; 1), (Object.new; 2)]), (Object.new; 3)]))
