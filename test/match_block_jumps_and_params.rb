# A block of match leaves by next with its value, takes every shape of
# parameter, and stands beside a program class's own match.
class Own
  def match(re) = yield(1)
end

o = [Own.new, "abc"]
p o[0].match(/#{"b"}/) { |m| m }
p o[1].match(/#{"b"}/) { |m| m.to_s }
p o[0].match(/b/) { |m| m }
p o[1].match(/b/) { |m| m.to_s }

def scan_all(x)
  r = []
  3.times do |i|
    r << x.match(/(\w)(\d)?/) { |m, *rest| next i if i == 1; [m[1], rest, i] }
    r << :step
  end
  r
end
p scan_all("ab"), scan_all(:c1)

x = ARGV.empty? ? "abc" : 5
p(x.match(/#{"b"}/) { |m| next :early if m[0] == "b"; 1 })
p(x.match(/z/) { |m| next :early; 1 })
p("ab".match(/b/) { |m| break 7 })
p("ab".match(/b/) { it.pre_match }, "ab".match(/b/) { _1.pre_match })

# the position may change the subject, whose text is read after it
def grow(s) = (s.replace("xxab"); 2)
s = +"ab"
p s.match(/a/, grow(s))
s = +"ab"
p(/a/.match(s, grow(s)))
s = [+"ab", 1][0]
p s.match(/a/, grow(s)), s.match?(/a/, 3)
[nil, 3, :sa, "sa", /a/].each do |v|
  p v.match(/a/, 1)
rescue => e
  puts "#{e.class}: #{e.message}"
end
p [*"a".."e"], [*"az"..."bc"], [1, *"b".."a", *"a".."b"]
s = [+"ab", 1][0]
p(/a/.match?(s, grow(s)))
s = +"ab"
p(/a/.match?(s, grow(s)), /b/.match?(nil, 1), /b/.match?(:abb, 2))
begin
  /a/.match?(3, 0)
rescue TypeError => e
  puts e.message
end
