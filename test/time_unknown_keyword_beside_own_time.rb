# a keyword the core Time does not take raises beside a Time of the program's, whose own calls keep theirs
module Z
  class Time
    def self.now(**k) = [:mine, k]
    def self.at(*a, **k) = [:at, a, k]
  end
  def self.t = Time.now(foo: 1)
  def self.o = ::Time.now(foo: 1)
  def self.a = Time.at(0, foo: 1)
end
module Z
  class In
    def t = Time.now(foo: 2)
  end
end
class Sub
  include Z
  def t = Time.now(foo: 3)
end
class Out
  def t = Time.now(foo: 4)
  def at = Time.at(0, foo: 5)
  def h(h) = Time.now(**h)
end
def try(l)
  r = yield
  puts "#{l}: #{r.is_a?(Time) ? r.to_i.class : r.inspect}"
rescue StandardError => e
  puts "#{l}: #{e.class}: #{e.message}"
end
try("in Z") { Z.t }
try("::Time in Z") { Z.o }
try("at in Z") { Z.a }
try("in a class of Z") { Z::In.new.t }
try("in a class that includes Z") { Sub.new.t }
try("in another class") { Out.new.t }
try("at in another class") { Out.new.at }
try("top now") { Time.now(foo: 1) }
try("top at") { Time.at(0, foo: 1) }
try("top new") { Time.new(2000, foo: 1) }
try("top new in") { Time.new(2000, 1, 1, foo: 1, in: "UTC") }
try("top **") { h = { foo: 1 }; Time.now(**h) }
try("empty **") { Out.new.h({}) }
try("in: **") { Out.new.h({ in: "UTC" }) }
try("bad **") { Out.new.h({ bar: 1 }) }
try("at **") { h = { in: "UTC" }; Time.at(0, **h).to_s }
def v(x) = (puts "v#{x}"; x)
e = {}
b = { bar: 1 }
try("in:, **empty") { Time.now(in: "+01:00", **e).utc_offset.to_s }
try("in:, **bad") { Time.at(0, in: "UTC", **b) }
try("order") { Time.at(v(0), foo: v(1), bar: v(2)) }
try("String key") { Time.now("foo" => 1) }
try("too many") { Time.now(1, foo: 1) }
try("splat") { a = [2000, 1]; Time.new(*a, foo: 1) }
try("block") { Time.now(foo: 1) { 2 } }
pr = proc { 1 }
try("&proc") { Time.now(foo: 1, &pr) }
class ToProc; def to_proc = (puts "to_proc"; proc { 1 }); end
try("&object") { Time.at(0, foo: v(1), &ToProc.new) }
try("&bad") { Time.now(foo: 1, &5) }
try("public_send") { Time.public_send(:now, foo: 1) }
try("a local") { k = Time; k.now(foo: 1) }
