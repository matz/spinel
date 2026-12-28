# An Array a Hash holds takes a value of another kind through the block of
# any iterator that yields it, and through a `for` loop.
h = {1=>[1]}; h.transform_values { |v| v << :s }; p h
h = {1=>[1]}; h.keep_if { |k, v| v << :s }; p h
h = {1=>[1]}; h.delete_if { |k, v| v << :s; false }; p h
h = {1=>[1]}; h.select! { |k, v| v << :s }; p h
h = {1=>[1]}; h.any? { |k, v| v << "a"; false }; p h
h = {1=>[1]}; h.all? { |k, v| v << nil }; p h
h = {1=>[1]}; h.sum { |k, v| v << :s; 1 }; p h
h = {1=>[1]}; h.count { |k, v| v << 2.5 }; p h
h = {1=>[1]}; h.partition { |k, v| v << :s }; p h
h = {1=>[1]}; h.group_by { |k, v| v << :s; 1 }; p h
h = {1=>[1]}; h.reverse_each { |k, v| v << 2.5 }; p h
h = {1=>[1]}; h.to_a.each { |k, v| v << :s }; p h
h = {1=>["a"]}; h.each_value.with_index { |v, i| v << i }; p h
a = [[1]]; a.each.with_index(1) { |v, i| v << :s }; p a
h = {1=>[1]}; for k, v in h do v << :s end; p h
rows = [[1, [2]], [3, [4]]]; for a, b in rows do b << :s end; p rows
