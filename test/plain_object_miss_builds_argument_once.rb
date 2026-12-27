# the NoMethodError of a bare Object.new names an Array or Hash literal among
# the arguments, and the call on a value that has the method builds it once
def t
  yield
rescue NoMethodError => e
  p e.message, e.args
end
[Object.new, { "a" => 1 }].each do |v|
  t { p v.merge({ "x" => 1 }) }
  t { p v.merge({ "x" => [1, 2] }) }
end
[Object.new, [1, 2, 3]].each do |v|
  t { p v.zip([4, 5, 6]) }
  t { p v.values_at(0, 2) }
  t { p v.size, v[1] }
end
[[1, 2], [1.5], ["a"], [:b], [], [nil, 1]].each { |v| p v.size, v[0], v[-1], v[5] }
