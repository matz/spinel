# A member of an OpenStruct named like a method the OpenStruct has (class,
# hash, to_s, dup, ...) answers ahead of the method, as CRuby defines the
# member's reader on the object.
require "ostruct"
o = OpenStruct.new(class: 1, hash: 2, to_s: "ts", inspect: "ins", to_h: 5, send: 6, methods: [7],
                   display: 8, itself: 9, nil?: 10, frozen?: 11, dup: 12, clone: 13, tap: 14,
                   then: 15, is_a?: 16, freeze: 17, each_pair: 18, instance_variables: 19,
                   kind_of?: 20, yield_self: 21)
p o.class, o.hash, o.to_s, o.inspect, o.to_h, o.send, o.methods, o.display, o.itself
p o.nil?, o.frozen?, o.dup, o.clone, o.tap, o.then, o.is_a?, o.freeze, o.each_pair
p o.instance_variables, o.kind_of?, o.yield_self
# the bang names are the methods
p o.class!, o.to_h!.size, o.dup!.class!, o.to_s!.size > 20, o.hash!.class

# without the member, the method
q = OpenStruct.new(name: "n")
p q.class, q.to_s, q.inspect, q.to_h, q.nil?, q.frozen?, q.itself == q, q.is_a?(OpenStruct), q.send(:name)
p q.dup.name, q.clone.name, q.then { |x| x.name }, q.tap { |x| x.name }.name, q.hash == q.dup.hash
begin
  q.send
rescue ArgumentError => e
  p e.message
end
begin
  q.is_a?
rescue ArgumentError => e
  p e.message
end

# a member given later, by a writer or by []=
q.class = 5
p q.class, q.class!
q[:hash] = 1
q["to_s"] = "later"
p q.hash, q.to_s
r = OpenStruct.new
p r.dup.class, r.to_h
r.dup = nil
p r.dup, r.to_h

# a boxed receiver: an OpenStruct among other values
vals = [o, q, 5, "s", nil, [1], :sym, 2.5]
vals.each { |x| p [x.class, x.to_s, x.nil?, x.frozen?] }
h = { a: o, b: q, c: 3 }
p h[:a].class, h[:b].class, h[:c].class, h[:a].to_s, h[:c].to_s
def klass_of(x) = x.class
p klass_of(o), klass_of(q), klass_of(1), klass_of(nil)

# the receiver is read once
$n = 0
def made = ($n += 1; OpenStruct.new(class: :member))
p made.class, $n
def plain = ($n += 1; OpenStruct.new(x: 1))
p plain.class, $n
