# The inspect and the to_s of a subclass of a builtin class, or of one object, are used wherever a value is written
class Se < String; def inspect = "SE#{super}"; end
class Ae < Array; def inspect = "AE" + super; def to_s = "T" + super; end
class He < Hash; def inspect = "HE" + super; end
class Ee < StandardError; def inspect = "EE"; end
class Plain < String; end
def show(x)
  p x
  puts x.inspect, "#{x}", [x].inspect, [[x], 1].to_s, { a: x }.inspect, { x => 1 }.inspect
  puts [x, 1].join("-"), format("%p %s", x, x), Struct.new(:m).new(x).inspect, Data.define(:m).new(m: x).inspect
  o = Object.new
  o.instance_variable_set(:@v, x)
  puts o.inspect.sub(/0x\h+/, "")
  puts [x].each.inspect, [x].lazy.inspect
  begin
    {}.fetch(x)
  rescue KeyError => e
    puts e.message
  end
end
[Se.new("e"), Ae.new([1, Se.new("z")]), He.new.merge!(a: Ae.new([2])), Ee.new("m"), Plain.new("q")].each { |x| show x }
s = +"one"
def s.inspect = "ONE"
a = [1]
def a.inspect = "LIST"
e = RuntimeError.new("r")
def e.inspect = "ERR"
[s, a, e].each { |x| show x }
p "one", [1], RuntimeError.new("r")
r = Ae.new([1])
r << r
p r, r.to_s
class Te < Time; def inspect = "TE" + super; def to_s = "TT" + super; end
t = Te.at(0).utc
p t, [t]
puts t.to_s, "#{t}", [t].join
class Time; def inspect = "TIME"; end
p Time.at(0), [Time.at(0)]
class Symbol; def inspect = "SYM"; end
p :a, [:b, 1, nil], { c: :d }
class Se; def inspect = nil; end
p Se.new("e"), [Se.new("e")]
