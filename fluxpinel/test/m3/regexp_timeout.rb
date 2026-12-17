p [Regexp.respond_to?(:timeout), Regexp.respond_to?(:timeout=)]
p Regexp.timeout
p(Regexp.timeout = 1)
p Regexp.timeout
p(/a/.timeout)
p(Regexp.timeout = 2.5)
p Regexp.timeout
p(Regexp.timeout = Rational(1, 2))
p Regexp.timeout
p Regexp.send(:timeout=, 3)
p Regexp.timeout
Regexp.timeout ||= 1
p Regexp.timeout
p(Regexp.timeout = nil)
p Regexp.timeout
[0, -1, -0.5].each do |v|
  begin
    Regexp.timeout = v
  rescue ArgumentError => e
    p [e.class, e.message]
  end
end
begin
  Regexp.timeout = "a"
rescue TypeError => e
  p [e.class, e.message]
end
p Regexp.timeout
[Float::INFINITY, 1e30, 1e19, 1e10, 0.3, 1.5e-9, 5e-10].each do |v|
  Regexp.timeout = v
  p [v, Regexp.timeout]
end
begin
  Regexp.timeout = -Float::INFINITY
rescue ArgumentError => e
  p [e.class, e.message]
end
