# A method of every object defined in Object: a value of a builtin class that has the method itself keeps its own,
# and every other value, boxed or not, answers Object's.
class K; end
class Blank < BasicObject; def initialize(x) = @x = x; end
S = Struct.new(:a)

def show(vals)
  puts vals.map { |v|
    begin
      r = yield v
      Symbol === r ? r.name : r.inspect
    rescue NoMethodError, TypeError => e
      e.class.name
    end
  }.join(" ")
end

class Object
  def to_s = "o"
  def inspect = "i"
end

vals = [Object.new, K.new, [1].each, Mutex.new, Queue.new, Random.new(1), 1, 2.5, 2**70, :a, nil, true, "s", [1], { a: 1 }, 1..2,
        3r, 2i, /x/, S.new(1), RuntimeError.new("m"), "ab".match(/a/), Time.at(0).utc, Comparable, K]
vals.each do |v|
  puts ["#{v}", v.to_s, v.inspect, [v].inspect, [v].join("-"), "%s %p" % [v, v], String(v)].join(" | ")
end
vals.first(6).each { |v| puts v; p v; print v, "\n"; $stdout << v << "\n" }
o = Object.new
puts o, "#{o}", [o, [K.new]].join(","), ({ o => [o] }).to_s
puts to_s, inspect, "#{self}"
begin
  [Blank.new(1), 1].each { |v| puts v.to_s }
rescue NoMethodError => e
  puts e.name
end

class Object
  def ==(x) = :o
  def hash = 77
  def eql?(x) = :o
  def equal?(x) = x == 1 ? :o : super
  def is_a?(x) = x == Array ? :o : super
  def instance_of?(x) = x == Array ? :o : super
  def =~(x) = :o
  def freeze = :o
end
vals = [1, 2.5, :a, nil, "s", [1], { a: 1 }, 1..2, 3r, RuntimeError.new("m"), [1].each, K, K.new, Object.new]
puts vals.map { |v| v.hash == 77 ? "o" : "own" }.join(" ")
show(vals) { |v| v == 3 }
show(vals) { |v| v.eql?(3) }
show(vals) { |v| v.equal?(1) }
show(vals) { |v| v.equal?(v) }
show(vals) { |v| v.is_a?(Array) }
show(vals) { |v| v.is_a?(Integer) }
show(vals) { |v| v.instance_of?(Array) }
show(vals) { |v| v.instance_of?(K) }
show(vals) { |v| v =~ /s/ }
puts vals.map { |v| Symbol === v.freeze ? "o" : "own" }.join(" ")
