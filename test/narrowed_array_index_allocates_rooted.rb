# spinel: gc-stress
# A boxed value narrowed to an Array is read through a copy; that copy
# stays rooted while an index that allocates is built, whichever order
# the C compiler runs the operands in.
class T
  def render(r = nil, &)
    case r
    when Array
      render(("x".dup; r[("x".dup; 0)]), &)
    else
      p r
    end
  end
  def pick(r)
    r.is_a?(Array) ? r.at(("x".dup; 1)) : r
  end
end
T.new.render(("x".dup; [("x".dup; [(Object.new; 5)])])) { :hi }
p T.new.pick([1, [2, 3]][1])
p T.new.pick(("x".dup; 7))
