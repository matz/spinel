# undef_method of a name Enumerable gives: a call on an object of the class raises, whatever walks serve the name.
class Gone
  include Enumerable
  def each = (yield 1; yield 2; self)
  undef_method :each_with_index, :each_slice, :find, :group_by, :inject, :each_entry, :partition, :flat_map
end

class Sub < Gone; end

class Back < Gone
  def find = :own
end

def try(n)
  p [n, yield]
rescue NoMethodError => e
  p [n, e.message, e.name, e.args, e.receiver.class]
end

g = Gone.new
try(:ewi) { g.each_with_index { |v, i| p [v, i] } }
try(:ewi_none) { g.each_with_index }
try(:slice) { g.each_slice(2) { |s| p s } }
try(:find) { g.find { |v| v > 1 } }
try(:detect) { g.detect { |v| v > 1 } }
try(:group) { g.group_by { |v| v.odd? } }
try(:inject) { g.inject(1, :+) }
try(:reduce) { g.reduce(1, :+) }
try(:entry) { g.each_entry { |v| p v } }
try(:part) { g.partition { |v| v.odd? } }
try(:flat) { g.flat_map { |v| [v, v] } }
try(:map) { g.map { |v| v + 1 } }

s = Sub.new
try(:sub) { s.find { |v| v > 1 } }
try(:sub_ewi) { s.each_with_index { |v, i| p v } }
b = Back.new
try(:back) { b.find }

# a variable that holds either
def held(x) = try(:held) { x.group_by { |v| v } }
held(Gone.new)
held(Sub.new)

# the receiver and the arguments run first, once each
def say(x) = (p x; x)
try(:order) { (p :recv; Gone.new).each_slice(say(2)) { } }

# a method_missing answers
class Miss
  include Enumerable
  def each = yield(1)
  undef_method :group_by, :each_with_index
  def method_missing(n, *a) = [:mm, n, a]
  def respond_to_missing?(*) = true
end
m = Miss.new
try(:mm) { m.group_by { |v| v } }
try(:mm_ewi) { m.each_with_index }

# before the undef runs, Enumerable's answers
class Late
  include Enumerable
  def each = (yield 1; yield 2; self)
end
l = Late.new
try(:late) { l.group_by { |v| v.odd? } }
class Late
  undef_method :group_by
end
try(:late) { l.group_by { |v| v.odd? } }

# ...with the block, whose expression runs once
class Took
  include Enumerable
  def each = yield(1)
  undef_method :group_by
  def method_missing(n, *a, &b) = [:mm, n, a, b&.call(3)]
  def respond_to_missing?(*) = true
end
def made = (p :made; proc { |v| v + 1 })
try(:took) { Took.new.group_by(&made) }
