# OpenStruct#each_pair, #to_h with a block and #dig walk the members, on a
# receiver typed as an OpenStruct and on a boxed one.
require "ostruct"

os = OpenStruct.new(name: "John", age: 70, h: { a: [1, { b: 2 }] })

# to_h's block makes the pairs
p os.to_h
p os.to_h { |k, v| [k.to_s, v.to_s] }
p os.to_h { |k| [k, 1] }
flip = proc { |k, v| [v, k] }
p os.to_h(&flip).values
begin
  os.to_h { |k, v| k }
rescue TypeError => e
  puts e.message
end
begin
  os.to_h { |k, v| [k] }
rescue ArgumentError => e
  puts e.message
end

# each_pair
r = os.each_pair { |k, v| puts "#{k}=#{v.inspect}" }
p r.equal?(os), r.class
os.each_pair { |pair| p pair }
os.each_pair { p _1 => _2 }
p(os.each_pair { |k, v| break v if k == :age })
p(os.each_pair { |k, v| break })
p(os.each_pair { |k, v| break k if v == :none }.equal?(os))
os.each_pair { |k, v| next if k == :age; p k }
blk = proc { |k, v| p [v, k] }
os.each_pair(&blk)
e = os.each_pair
p e.class, e.size, e.next
p e.inspect == "#<Enumerator: #{os.inspect}:each_pair>"
p os.each_pair.to_a
p os.each_pair.map { |k, v| k }
p os.each_pair.with_index.map { |(k, v), i| [i, k] }
p os.each_pair.to_h { |k, v| [k, v.class] }
p OpenStruct.new.each_pair { |k, v| p k }
p OpenStruct.new.to_h { |k, v| [v, k] }

# the walk is of the members themselves
begin
  os.each_pair { |k, v| os.later = 1 }
rescue => e
  puts e.class
end
os.each_pair { |k, v| os[k] = v.to_s if k == :age }
p os.age

# dig
os = OpenStruct.new(name: "John", h: { a: [1, { b: 2 }] }, o: OpenStruct.new(x: [5, 6]))
p os.dig(:name), os.dig("name"), os.dig(:none), os.dig(:none, :x)
p os.dig(:h, :a, 1, :b)
p os.dig(:o, :x, -1), os.dig("o", "x", 0)
keys = [:h, :a, 0]
p os.dig(*keys)
begin
  os.dig(1)
rescue TypeError => e
  puts e.message
end
begin
  os.dig(:name, 0)
rescue TypeError => e
  puts e.message
end
p({ k: os }.dig(:k, :o, :x, 1))
p [os].dig(0, :name)

# boxed, beside a Hash, a Struct and a class with an each_pair of its own
S = Struct.new(:a, :b)
class Own
  def each_pair
    yield :own, 1
    :answer
  end
  def to_h = { own: 1 }.to_h { |k, v| yield(k, v) }
end
[os, { q: 1 }, S.new(3, 4), Own.new].each do |x|
  r = x.each_pair { |k, v| print k, " " }
  puts
  p r.equal?(x) || r
  p x.to_h { |k, v| [k.to_s, 0] }
  p(x.each_pair { |k, v| break k })
end
[os, { name: 7 }, S.new(3, 4)].each do |x|
  p x.each_pair.to_a.size
  p x.dig(:name) unless x.is_a?(S)
end
p [os, 1][0].each_pair.inspect == "#<Enumerator: #{os.inspect}:each_pair>"
begin
  [os, 1][1].each_pair { |k, v| p k }
rescue NoMethodError => e
  puts e.message
end

# a nil OpenStruct
none = ARGV.empty? ? nil : OpenStruct.new(a: 1)
p none&.each_pair { |k, v| p k }
p none&.to_h { |k, v| [v, k] }
p os&.to_h { |k, v| [k, 1] }
p os&.each_pair { |k, v| k }.equal?(os)

# a member of the name answers first
m = OpenStruct.new(each_pair: 1, to_h: 2)
p m.each_pair, m.to_h
p m.respond_to?(:dig), m.respond_to?(:each_pair)
