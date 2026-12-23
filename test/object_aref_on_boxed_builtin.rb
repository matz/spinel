# A program's Object#[] answers for a boxed value whose class has no [] of
# its own (a Rational, a Time, a Range, nil, ...), where the read answered
# nil; a class with its own [] still answers it.
class Object
  def [](*a) = "Object#[]#{a.inspect}"
  def fetch(k) = "Object#fetch(#{k})"
end
vals = [3r, Time.at(0), Complex(1, 2), Object.new, 1..3, /x/, nil, 1.5, true,
        StandardError.new("e"), [1, 2, 3], {0 => :z, "k" => :s}, "str", :sym,
        ->(x, y = 0) { [x, y] }]
vals.each do |v|
  p [(v[0] rescue $!.class), (v["k"] rescue $!.class), (v[:a] rescue $!.class)]
end
[3r, Time.at(0), 1..3, nil, [1, 2, 3], "str"].each { |v| p v[0, 1] }
[3r, 1..3, nil].each { |v| p v.fetch(0) }
p [[1, 2], 3r][0].fetch(1)
