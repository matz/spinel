# Arguments of the wrong kind raise what the C extension's conversions raise,
# and a fractional year is the year it is in.
require "date"

def try(label)
  puts "#{label}: #{yield.inspect}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end

d = Date.new(2001, 2, 3)
t = DateTime.new(2001, 2, 3, 4, 5, 6, "+7")
[2000.9, 1900.5, -0.5, -3.5, Rational(8001, 4), nil, "2000", :a, Float::NAN].each do |y|
  try("leap? #{y.inspect}") { [Date.leap?(y), Date.gregorian_leap?(y), Date.julian_leap?(y)] }
end
[nil, true, false, "x", :a].each do |sg|
  try("start #{sg.inspect}") { Date.new(2001, 2, 3, sg) }
  try("new_start #{sg.inspect}") { s = t.new_start(sg); s }
  try("valid_date? #{sg.inspect}") { v = Date.valid_date?(2001, 2, 3, sg); v }
end
[nil, true, "1", :a, d, 1.9, -1.1].each do |n|
  try(">> #{n.inspect}") { d >> n }
  try("next_month #{n.inspect}") { t.next_month(n) }
end
try("next_year") { d.next_year("x") }
[nil, "x", :a, 5].each do |lim|
  try("upto #{lim.inspect}") { d.upto(lim) { } }
  try("downto #{lim.inspect}") { d.downto(lim) { break 1 } }
  try("step #{lim.inspect}") { t.step(lim, 2) { } }
end
try("upto a day number") { a = []; d.upto(d.jd + 1) { |x| a << x.day }; a }
[1, "x", {}, :year, false, [:year], []].each do |k|
  try("keys #{k.inspect}") { d.deconstruct_keys(k) }
  try("datetime keys #{k.inspect}") { t.deconstruct_keys(k) }
end
try("_load") { Date._load(Marshal.dump(d)) }
try("_load array") { Date._load(Marshal.dump([0, 2451944, 0, 0, 0, 2299161.0])) }
