require_relative "timespec"
def attempt
  p yield
rescue TypeError, ArgumentError, RangeError => e
  p e.class
end

[0, -5, 1.25, -1.25, 1.9999999999, -1.9999999999, 0.5e-9, -0.5e-9, -1e-10, 5r / 4, -1r / 3,
 2**40, 1180591620717411303424, 1e30, Float::NAN, Float::INFINITY, -Float::INFINITY, nil, "5", Time.at(7, 8999, :nsec),
 Time.at(-3, 500, :nsec)].each do |v|
  attempt { TimeParts.spec(v) }
  attempt { TimeParts.duration(v) }
  attempt { TimeParts.timeval(v) }
  attempt { TimeParts.interval(v) }
end
