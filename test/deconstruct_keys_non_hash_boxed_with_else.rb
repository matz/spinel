class A; def deconstruct_keys(k) = 5; end
class C; def deconstruct_keys(k) = {x: 1}; end
y = [A.new, C.new].first
r = begin
  case y
  in {x:} then [:matched, x]
  else :else_branch
  end
rescue TypeError => e
  [:TypeError, e.message]
end
p r
z = [A.new, C.new].first
r2 = (z in {x:}) rescue :rescued
p r2
def m(o)
  case o
  in {x: Integer => v} then v
  else :nomatch
  end
rescue TypeError => e
  e.message
end
p m(A.new), m(C.new), m({x: 3})
