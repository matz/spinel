# A held Lazy's + takes whatever has an each, and its rewind also rewinds the source, as CRuby's does; that of a stage does not.
require "stringio"

class Tail
  def each
    yield 8
    yield 9, 10
  end
end
l = [1].lazy
p (l + Tail.new).to_a, (l + Tail.new).first(2), (l + Tail.new + [3]).map { |x| [x] }.to_a
begin
  (l + 5).to_a
rescue NoMethodError => e
  puts e.message
end

class Source
  include Enumerable
  def each
    yield 1
    yield 2
  end
  def rewind = puts("rewound")
end
l = Source.new.lazy
p l.next, l.next, l.rewind.equal?(l), l.next
m = Source.new.lazy.map { |x| x * 2 }
p m.next
m.rewind
p m.next

l = StringIO.new("a\nb\n").lazy
p l.next, l.next
l.rewind
p l.next

e = [7, 8].each
l = e.lazy
p e.next, l.next
l.rewind
p e.next, l.next
