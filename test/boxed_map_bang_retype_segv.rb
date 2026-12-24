def pick(n) = n > 0 ? [1, 2] : "s"
f = pick(1)
f.map! { |x| x.to_s }
p f
