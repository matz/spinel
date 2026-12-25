# Time.at, Time.now and Time.new raise for a keyword they do not take
def try
  r = yield
  puts "#{r.inspect}"
rescue => e
  puts "#{e.class}: #{e.message}"
end
t = Time.at(0, in: "UTC")
try { Time.at(t, 5, foo: 1) }
try { Time.at(0, foo: 1) }
try { Time.at(0, 5, foo: 1) }
try { Time.at(0, 5, :nsec, foo: 1) }
try { Time.at(0, in: "UTC", foo: 1) }
try { Time.at(0, foo: 1, bar: 2) }
try { Time.at(t, foo: 1) }
try { Time.at(0, "in" => "UTC") }
h = { foo: 1 }
try { Time.at(0, **h) }
i = { in: "UTC" }
try { Time.at(0, **i) }
try { Time.at(0, 5, **i) }
try { Time.now(foo: 1) }
try { Time.now(in: "UTC", foo: 1).class }
try { Time.at(Integer("z"), foo: 1) }
try { Time.at(0, foo: Integer("z")) }
try { Time.new(2000, foo: 1) }
try { Time.new(2000, 1, 1, in: "UTC", foo: 1) }
# (the positionals and the values run first, in order, once)
def v(x) = (puts "v #{x.inspect}"; x)
try { Time.at(v(0), in: v("UTC"), foo: v(1)) }
try { Time.at(v(0), foo: v(1), in: v("bad")) }
try { Time.new(v(2000), v(2), foo: v(1), precision: v(3)) }
try { Time.new("2000-01-01 00:00:00", foo: 1) }
try { Time.new("2000-01-01 00:00:00", in: "UTC", foo: 1) }
try { Time.new(foo: 1) }
try { Time.at(0, "a b": 1) }
try { Time.at(0, 5 => 1) }
a = [0, 5]
try { Time.at(*a, foo: 1) }
try { Time.at(0, 5, :bad, foo: 1) }
try { Time.at(foo: 1) }
# (a block argument runs after the values)
def blk = (puts "blk"; proc { 1 })
pr = proc { 1 }
try { Time.at(0, foo: v(1), &blk) }
try { Time.at(0, in: "UTC", foo: 1, &blk) }
try { Time.now(foo: 1, &blk) }
try { Time.new(2000, foo: 1, &blk) }
try { Time.at(0, foo: 1, &pr) }
try { Time.at(0, foo: 1) { 2 } }
try { Time.at(0, foo: 1, &Integer("z")) }
class ToProc; def to_proc = (puts "to_proc"; proc { 1 }); end
class NotProc; def to_proc = 1; end
try { Time.at(0, foo: 1, &ToProc.new) }
try { Time.at(0, foo: 1, &NotProc.new) }
try { Time.now(foo: 1, &Object.new) }
try { Time.new(2000, foo: 1, &5) }
try { Time.at(0, foo: 1, &nil) }
try { Time.at(0, foo: 1, &:to_s) }
try { Time.at(0, foo: 1, &method(:v)) }
# the keywords each takes
try { Time.at(0, in: "UTC") }
try { Time.at(0, 5, in: "+09:00").nsec }
try { Time.new(2000, 1, 1, in: "UTC") }
try { Time.new("2000-01-01 00:00:00.123456", in: "UTC", precision: 3).nsec }
try { Time.now(in: "UTC").utc? }
