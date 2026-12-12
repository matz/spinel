# SecureRandom.random_number and rand in CRuby's forms: an Integer bound
# answers an Integer below it, a Float bound a Float below it (0.0...1.0
# for one not positive), a Range a value in it (Integer for Integer ends),
# no argument, nil or an empty Range a Float in 0.0...1.0, anything else
# ArgumentError.
require "securerandom"

20.times do
  i = SecureRandom.random_number(7)
  raise "int #{i}" unless i.is_a?(Integer) && i >= 0 && i < 7
  f = SecureRandom.random_number(2.5)
  raise "float #{f}" unless f.is_a?(Float) && f >= 0.0 && f < 2.5
  u = SecureRandom.random_number
  raise "unit #{u}" unless u.is_a?(Float) && u >= 0.0 && u < 1.0
  n = SecureRandom.random_number(nil)
  raise "nil #{n}" unless n.is_a?(Float) && n >= 0.0 && n < 1.0
  g = SecureRandom.random_number(-3.5)
  raise "neg #{g}" unless g.is_a?(Float) && g >= 0.0 && g < 1.0
  r = SecureRandom.random_number(11...13)
  raise "range #{r}" unless r.is_a?(Integer) && r >= 11 && r < 13
  q = SecureRandom.random_number(5..5)
  raise "point #{q}" unless q == 5
  h = SecureRandom.random_number(0.6..0.9)
  raise "frange #{h}" unless h.is_a?(Float) && h >= 0.6 && h <= 0.9
  d = SecureRandom.rand(3)
  raise "rand #{d}" unless d.is_a?(Integer) && d >= 0 && d < 3
  e = SecureRandom.rand
  raise "rand unit #{e}" unless e.is_a?(Float) && e >= 0.0 && e < 1.0
end
puts "forms ok"

seen = {}
256.times { seen[SecureRandom.random_number] = true }
puts seen.size == 256

[1...1, 3..1, 2.0...2.0].each do |empty|
  v = SecureRandom.random_number(empty)
  puts v.is_a?(Float) && v >= 0.0 && v < 1.0
end

["7", :sym].each do |bad|
  begin
    SecureRandom.random_number(bad)
  rescue ArgumentError => e
    puts e.message
  end
end

[(..3), (1..)].each do |open|
  begin
    SecureRandom.random_number(open)
  rescue Errno::EDOM => e
    puts e.message
  end
end

v = SecureRandom.random_number(10**6)
p v.is_a?(Integer) && v < 10**6
