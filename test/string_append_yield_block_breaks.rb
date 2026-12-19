def g
  s = +""
  s << yield(1)
end
p g { |x| break 5 }
def h
  s = +"a"
  s << yield(2)
  s
end
p h { |x| break x * 3 }
