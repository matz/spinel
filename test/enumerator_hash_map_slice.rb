h = {a: 1, b: 2}
h.map.each_slice(1) { |s| p s; h[:b] = 4 }
h.collect.each_slice(1) { |s| p s; h[:b] = 5 }
