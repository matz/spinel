# count(x) of a Float Range held beside a value of another class: a Range that
# has no members to walk raises as the count of the Range itself does.
def try(name)
  puts "#{name}: #{yield.inspect}"
rescue TypeError => e
  puts "#{name}: #{e.class}: #{e.message}"
end

def splat(*values) = yield(*values)

[1.5..2.5, 1..3.5, 1...3.0, nil..2.5, 1..3, "abca"].each_with_index do |v, i|
  try("count #{i}") { v.count(i == 5 ? "a" : 3) }
end
try("block") { splat(1.5..2.5, 1, &:count) }
try("walked") { splat(1..3.5, 2, &:count) }
