# The NoMethodError of to_i(base) on a value whose class is not known holds the base, as it was passed
def args(v, base)
  v.to_i(base)
rescue NoMethodError => e
  [e.name, e.args, e.receiver.class]
rescue ArgumentError => e
  e.message
end
def sixteen(v)
  v.to_i(16)
rescue NoMethodError, ArgumentError => e
  e.is_a?(NoMethodError) ? e.args : e.message
end
class Plain; end
V = [:a, [1], { a: 1 }, 1..2, true, Plain.new, "ff", nil, 5, 2.5]
V.each do |v|
  p sixteen(v), args(v, 16)
  p args(v, [8, "x"][0])
end
p args([1], "x"), args([1], nil), args(:a, "a" + "b"), args({ b: 2 }, [1, [2]])
