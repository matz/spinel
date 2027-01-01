# spinel: int64
# An UnboundMethod of a top-level def bound to a value whose class only the run knows: the text names that class,
# and the call gets the value itself.
def who = self

def shown(m) = m.inspect.sub(/ [^ ]*:\d+>\z/, ">")

module Plain; end
module Reads
  class << self
    attr_reader :level
  end
end
module Own
  def self.x = 1
end
class Kind; end
class Below < Kind; end
class Row < Array; end
class Word < String; end
class Fault < StandardError; end

u = method(:who).unbind
values = [Plain, Reads, Own, Kind, Comparable, String, 7, 2.5, 2**80, :a, "s", nil, true, false, [1], { a: 1 }, 1..2, 3r,
          Kind.new, Below.new, Row.new, Word.new("w"), Fault.new("f"), Encoding::UTF_8, $stdout, Object.new, self]
values.each do |x|
  m = u.bind(x)
  GC.start
  puts shown(m), shown(m.unbind)
  p m.to_s == m.inspect, m.call.class, m.receiver.class
end

puts shown(u.bind(Reads))
row = Row.new
word = Word.new("w")
fault = Fault.new("f")
code = Encoding::UTF_8
p u.bind(row).call, u.bind(word).call, u.bind(fault).call, u.bind(code).call
puts shown(u.bind(row)), shown(u.bind(word)), shown(u.bind(fault)), shown(u.bind(code))

kind = ARGV.empty? ? Below.new : Kind.new
text = ARGV.empty? ? nil : "s"
puts shown(u.bind(kind)), shown(u.bind(text))
