def ymeth(a); yield a; end
def callself(depth)
  return [] if depth == 0
  ymeth(depth) { |x| callself(depth - 1) + [x] }
end
p callself(3)
