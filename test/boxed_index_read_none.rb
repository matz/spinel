# `x[k]` on a boxed object or IO, whose class has no [], and each_pair, each_key
# and each_value on a boxed Range or Enumerator: NoMethodErrors, where the read
# answered nil and the walk ran as each.
class Plain; end
S = Struct.new(:k)

def try
  yield
rescue StandardError => e
  puts "#{e.class}: #{e.message}"
end

ALL = [Plain.new, $stdout, Object.new.freeze, S.new(3), [1, 2], {k: 4, 0 => 5}, "ab", 5, nil, 1.5]
i = 0
ALL.each_with_index { |x, n| next if n == 2; try { p x[0] } }
ALL.each_with_index { |x, n| next if n == 2; try { p x[i] } }
ALL.each_with_index { |x, n| next if n == 2; try { p x[:k] } }
ALL.each_with_index { |x, n| next if n == 2; try { p x["k"] } }
ALL.first(2).each { |x| try { x[0] += 1 } }
ALL.first(2).each { |x| try { x[0] &&= 1; puts "no error" } }
ALL.first(2).each { |x| begin; x[i]; rescue NoMethodError => e; p e.name, e.args; end }
# (#args is the key the call was given, whatever its class)
KEYS = [nil, 1.5, [1], "k", :k, 0, 1..2]
ALL.first(2).each { |x| KEYS.each { |k| begin; x[k]; rescue NoMethodError => e; p e.args; end } }
ALL.first(2).each { |x| begin; x["k"]; rescue NoMethodError => e; p e.args; end }

# A Data has none either, and a Struct reads its member by a String.
D = Data.define(:k)
KEYS.first(6).each { |k| begin; [D.new(1), 0].first(1).each { |x| x[k] }; rescue NoMethodError => e; p e.args; end }
[D.new(1), 0].first(1).each { |x| begin; x["k"]; rescue NoMethodError => e; p e.message, e.args; end }
[D.new(1), 0].first(1).each { |x| begin; x[:k]; rescue NoMethodError => e; p e.args; end }

WALK = [1..2, "a".."b", 1.0..2.0, [1, 2].each, {a: 1}, S.new(9), [3]]
WALK.each { |x| try { x.each_pair { |a| p a } } }
WALK.each { |x| try { x.each_key { |a| p a } } }
WALK.each { |x| try { x.each_value { |a| p a } } }
