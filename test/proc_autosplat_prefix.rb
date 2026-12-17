pair = proc { |a, b, &block| [a, b] }
p pair.call([1, 2], **{})
p pair.call([1, 2])
wide = (1..200).to_a
p pair.call(wide)
p proc { |a, b = 8| [a, b] }.call(wide)
p proc { |a, *, b| [a, b] }.call(wide)
p proc { |a, *middle, b| [a, middle.size, b] }.call(wide)
