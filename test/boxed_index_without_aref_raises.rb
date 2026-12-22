# A boxed value whose class has no [] (Rational, Complex, a Range, Time,
# Regexp, an Exception, a bare Object) raises NoMethodError for every
# index form, where the read answered nil.
vals = [3r, Complex(1, 2), 1..4, 1.0..2.0, "a".."c", Time.at(0), /x/, Object.new,
        StandardError.new("e"), 1.5, nil, :sym, "str", [1, 2, 3], {1 => 2},
        ->(a, b = 0) { a + b }]
vals.each do |v|
  r = []
  r << (v[0] rescue $!.class)
  r << (v[1, 2] rescue $!.class)
  r << (v[0..1] rescue $!.class)
  r << (v["k"] rescue $!.class)
  p r
end
x = [3r, 1..4][0]
begin
  x[0]
rescue NoMethodError => e
  puts e.message
end
y = [1..4, 3r][0]
begin
  y[1, 2]
rescue NoMethodError => e
  puts e.message
end
