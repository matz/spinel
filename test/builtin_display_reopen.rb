# Boxed puts, interpolation, p and inspect run a builtin's reopened #to_s and #inspect
class Integer; def to_s(*) = "I!"; def inspect = "II!"; end
class Float; def to_s = "F!"; def inspect = "FI!"; end
class Symbol; def to_s = "S!"; def inspect = "SI!"; end
class TrueClass; def to_s = "T!"; def inspect = "TI!"; end
class FalseClass; def to_s = "Fa!"; def inspect = "FaI!"; end
class NilClass; def to_s = "N!"; def inspect = "NI!"; end
class Range; def to_s = "R!"; def inspect = "RI!"; end
class Time; def to_s = "Ti!"; def inspect = "TII!"; end
class MatchData; def to_s = "M!"; def inspect = "MI!"; end
class Array; def to_s = "A!"; end
class Hash; def to_s = "H!"; end

class Mine < Array; end

md = /a/.match("a")
vals = [1, 2.5, :s, true, false, nil, 1..2, Time.at(0), md, [1, "x"], { a: 1 }, "str"]
vals.each_with_index do |v, i|
  puts "#{i}:"
  puts v unless v.is_a?(Array)
  puts "#{v}"
  p v
  puts format("%s", v)
  puts format("%p", v)
  puts v.to_s
  puts v.inspect
end
puts [1, "z"].inspect
puts [nil, :s, true, false, 1..2].inspect
puts({ k: 1, j: "z" }.inspect)
puts [Mine.new].inspect
puts "#{Mine.new}"
puts "#{[Mine.new, "q"].first}"
