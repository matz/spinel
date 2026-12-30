# OpenStruct#each_pair and #to_h with a block walk the live members: a value is
# the one the member has when its turn comes, a member the block adds raises,
# and the walk ends with the OpenStruct. A block argument that is nil is none.
require "ostruct"
def try; r = yield; p r; rescue => e; puts "#{e.class}: #{e.message}"; end

# a member changed by the block, typed and boxed
os = OpenStruct.new(a: 1, b: 2)
try { os.to_h { |k, v| os.b = 9; [k, v] } }
os = OpenStruct.new(a: 1, b: 2)
r = os.to_h { |k, v| break :x if ARGV.include?("s"); os.b = 9; [k, v] }
p r
os = OpenStruct.new(a: 1, b: 2)
x = [os, 1][ARGV.size]
try { x.to_h { |k, v| os.b = 9; [k, v] } }
os.b = 2
r = x.to_h { |k, v| break :x if ARGV.include?("s"); os.b = 9; [k, v] }
p r
os.b = 2
pr = proc { |k, v| os.b = 9; [k, v] }
try { os.to_h(&pr) }
os.b = 2
try { x.to_h(&pr) }
os.b = 2
a = []
x.each_pair { |k, v| os.b = 9; a << [k, v] }
p a

# a member added by the block
os = OpenStruct.new(a: 1)
x = [os, 1][ARGV.size]
try { os.to_h { |k, v| os.later = 1; [k, v] } }
try { x.to_h { |k, v| os.later = 1; [k, v] } }
try { r = os.to_h { |k, v| break :x if ARGV.include?("s"); os.later = 1; [k, v] }; r }
try { r = x.to_h { |k, v| break :x if ARGV.include?("s"); os.later = 1; [k, v] }; r }
try { os.each_pair { |k, v| os.later = 1 } }
try { x.each_pair { |k, v| os.later = 1 } }
pr = proc { |k, v| os.later = 1; [k, v] }
try { x.to_h(&pr) }
try { os.to_h(&pr) }
p os
# the guard is gone after a raise, a break and a whole walk
r = x.to_h { |k, v| break k }
p r
os.fresh = 1
p x.to_h { |k, v| [v, k] }
os.fresher = 2
p os

# the Enumerator answers the OpenStruct
o = OpenStruct.new(a: 1, b: 2)
e = o.each_pair
p e.each { |k, v| p [k, v] }.class, e.each { |k, v| }.equal?(o)
p e.each { |k, v| break 5 }
e.next; e.next
begin; e.next; rescue StopIteration => s; p s.result.class, s.result.equal?(o); end
x = [o, { q: 1 }][ARGV.size]
f = x.each_pair
p f.each { |k, v| }.class
f.next; f.next
begin; f.next; rescue StopIteration => s; p s.result.class; end
p e, e.size, e.to_a, e.with_index.to_a
p e.with_index { |(k, v), i| }.class, e.with_object([]) { |x, m| m << x }
g = [{ q: 1 }, o][ARGV.size].each_pair
p g.each { |k, v| }.class
e.rewind
p e.next, e.peek
o.a = 7
p e.to_a

# a block argument that may be nil
o = OpenStruct.new(a: 1)
p o.each_pair(&nil).class, o.to_h(&nil)
def m(o, &b) = o.each_pair(&b)
def n(o, &b) = o.to_h(&b)
def an(o, &) = o.each_pair(&)
p m(o).class, m(o) { |k, v| p [k, v] }.class, n(o), n(o) { |k, v| [v, k] }
p an(o).class, an(o) { |k, v| p k }.class
b = ARGV.empty? ? nil : proc { }
p o.each_pair(&b).class, o.to_h(&b)
x = [o, 1][ARGV.size]
p x.each_pair(&nil).class, x.each_pair(&b).class, x.to_h(&nil), x.to_h(&b)
pr = proc { |k, v| p [k, v]; [v, k] }
p o.each_pair(&pr).class, o.to_h(&pr), x.each_pair(&pr).class, x.to_h(&pr)
c = 0
gb = -> { c += 1; nil }
p o.each_pair(&gb.call).inspect, c
z = o&.each_pair(&b)
p z.class
