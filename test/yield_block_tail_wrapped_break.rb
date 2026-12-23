# A block whose last statement is a break inside parentheses or a plain
# begin, its yield read as an Integer.
def ybw_f
  acc = 0
  acc += yield(1)
  acc
end
p ybw_f { |x| begin break x + 1 end }
p ybw_f { |x| (break x + 2) }
p ybw_f { |x| ((break x + 3)) }
p ybw_f { |x| begin; (break x + 4); end }
p ybw_f { |x| x + 10 }
