o = [1, 2]
z12 = proc { |q| q }.call(o).tap { |t| t << :k }
p o
