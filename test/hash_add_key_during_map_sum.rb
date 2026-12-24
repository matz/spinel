def try(n)
  yield
  puts "#{n}: no raise"
rescue => e
  puts "#{n}: #{e.class}"
end
h = {a: 1, b: 2}; try("each") { h.each { |k, v| h[:c] = 1 } }; p h
h = {a: 1, b: 2}; try("map") { h.map { |k, v| h[:c] = 1 } }; p h
h = {a: 1, b: 2}; try("sum") { h.sum { |k, v| h[:c] = 1; 0 } }; p h
h = {a: 1, b: 2}; try("to_h") { h.to_h { |k, v| h[:c] = 1; [k, v] } }; p h
h = {a: 1, b: 2}; try("sort_by") { h.sort_by { |k, v| h[:c] = 1; v } }; p h
h = {a: 1, b: 2}; try("transform_values!") { h.transform_values! { |v| h[:c] = 1; v } }; p h
