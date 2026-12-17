# Range#step with a stride read out of a mixed Array: a String Range takes
# only an Integer (any other stride fails to convert to String), a Float
# Range a number (any other value fails to coerce into Float).
strides = [{}, [], :a, nil, true, 1.5, 1r, 2, 0.5]
strides.each do |x|
  begin
    r = []
    ("a".."e").step(x) { |v| r << v }
    p r
  rescue TypeError => e
    p e.message
  end
end
strides.each do |x|
  begin
    r = []
    (1.0..2.0).step(x) { |v| r << v }
    p r
  rescue TypeError, ArgumentError => e
    p e.message
  end
end
