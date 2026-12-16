def change(s, result)
  s << "z"
  GC.start
  result
end

s = +"a"
p s + change(s, "!")

lo = +"a"
mid = +"aa"
bound = mid.clamp(lo, change(lo, "z"))
p bound.equal?(lo)
bound << "!"
p lo

r = +"a"
p r.clamp("aa", change(r, "z")).equal?(r)
