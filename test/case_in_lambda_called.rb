# A lambda in a pattern is called with the subject, whatever its body or its
# parameters look like, and wherever in the pattern it stands
def kind(x)
  case x
  in ->(v) { return v == "s" } then :s
  in ->(v) { next v == 1.5 } then :f
  in ->(v, w = 2) { v == w } then :two
  in ->(*v) { v == [:a] } then :a
  in ->(v) { return v > 9 if v.is_a?(Integer); false } | ->(v) { v.nil? } then :big_or_nil
  in [->(v) { v == 5 } => y, *] then [:in_array, y]
  in {k: ->(v) { return v == 5 }} then :in_hash
  in ->(v) { } then :never
  else :other
  end
end

["s", 1.5, 2, :a, 10, nil, [5, 1], [6, 1], {k: 5}, {k: 6}, 3].each { |x| p kind(x) }

r = case 5
    in ->(v) { v > 9 } => big then big
    in ->(v) { return v > 4 } if false then :guard
    in ->(v) { v > 4 } => small then small
    end
p r

p((5 in ->(v) { v > 9 }))
p(("s" in ->(v) { v.size == 1 }))
begin
  5 => ->(v) { v > 9 }
rescue NoMatchingPatternError
  puts "no match"
end

# a nil Integer or Float subject reaches the lambda as nil
def int_or_nil(x) = x ? 5 : nil
def float_or_nil(x) = x ? 5.5 : nil
n = int_or_nil(false)
p(case n; in ->(v) { return v.nil? } then :nil; else :other; end)
f = float_or_nil(false)
p(case f; in 7.5 | ->(v) { v.nil? } then :nil; else :other; end)

# the lambda is called before a later element of another class rules the Array out
begin
  p(case [1, 2]; in [-> { true }, String] then 1; else 2; end)
rescue ArgumentError
  puts "arity"
end
