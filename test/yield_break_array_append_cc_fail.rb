def h
  a = [1]
  a << yield(1)
end
p h { |x| break 5 }
p h { |x| break "s" }
