# Hash#replace takes the other Hash's compare_by_identity too, or its absence.
# The receiver kept its own.
def show(name)
  puts "#{name}: #{yield.inspect}"
end
show("symbol keys") { h = {a: 1}; h.replace({b: 2}.compare_by_identity); [h.keys, h.compare_by_identity?] }
show("symbol keys, from a plain one") { h = {a: 1}.compare_by_identity; h.replace({b: 2}); [h, h.compare_by_identity?] }
show("into an empty one") { h = {}; h.replace({a: 1}.compare_by_identity); h.compare_by_identity? }
show("from an empty one") { h = {a: 1}; h.replace({}.compare_by_identity); h.compare_by_identity? }
show("itself") { h = {a: 1}.compare_by_identity; h.replace(h); h.compare_by_identity? }

# from a plain Hash the keys are found by value again
show("string keys, from a plain one") do
  k = +"x"
  h = {}.compare_by_identity
  h[k] = 1
  h.replace({"x" => 2})
  [h.compare_by_identity?, h[k], h[+"x"]]
end
show("array keys, from a plain one") do
  h = {}.compare_by_identity
  h[[1]] = 1
  h.replace({[1] => 2})
  h[[1]] = 3
  [h, h.compare_by_identity?]
end
show("array keys") do
  k = [1]
  s = {}.compare_by_identity
  s[k] = 1
  h = {[2] => 1}
  h.replace(s)
  [h.compare_by_identity?, h[k], h[[1]]]
end

# out of an Array, and in a parameter
show("elements") do
  a = [{a: 1}, {b: 1}.compare_by_identity, 1]
  a[0].replace({c: 2}.compare_by_identity)
  a[1].replace({d: 2})
  [a[0].compare_by_identity?, a[1].compare_by_identity?, a[1]]
end
def replaced(a, b) = a.replace(b).compare_by_identity?
show("parameter") { [replaced({a: 1}, {b: 2}.compare_by_identity), replaced({a: 1}.compare_by_identity, {b: 2}), replaced({a: 1}, {b: 2})] }

# the methods that rewrite a Hash in place keep the mode it has
show("transform_values!") { h = {a: 1}.compare_by_identity; h.transform_values! { _1 + 1 }; h.compare_by_identity? }
show("update") { h = {a: 1}; h.update({b: 1}.compare_by_identity); h.compare_by_identity? }
