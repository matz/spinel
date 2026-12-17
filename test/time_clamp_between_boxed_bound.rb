# Time#clamp and #between? with a bound held in a slot of more than one
# type compare the value it holds, as Comparable does.
t = Time.utc(2010)
a = Time.utc(2000)
a = nil if ARGV.size > 99
p t.clamp(a, Time.utc(2005)).year
p t.between?(a, Time.utc(2005))
b = Time.utc(2020)
b = "x" if ARGV.size > 99
p t.clamp(Time.utc(2000), b).year
p t.between?(Time.utc(2000), b)
p t.clamp(a, b).year
[[nil, Time.utc(2005)], [Time.utc(2000), nil], ["x", Time.utc(2020)], [Time.utc(2020), Time.utc(2000)], [Time.utc(2000), 5], [Time.utc(2011), Time.utc(2012)]].each do |a, b|
  begin
    p t.clamp(a, b).year
  rescue ArgumentError => e
    p [:clamp, e.message]
  end
  begin
    p t.between?(a, b)
  rescue ArgumentError => e
    p [:between, e.message]
  end
end
