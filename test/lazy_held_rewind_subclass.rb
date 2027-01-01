# An Array subclass's own each under a held Lazy, a Lazy a flat_map block answers, the size of a sum, and which stages pass rewind on.
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue StandardError, StopIteration => e
  puts "#{n}: #{e.class}: #{e.message}"
end
class Tail < Array
  def each
    yield 1, 2
    yield
    yield 3
  end
end
def add(l, o) = l + o
t("sub +") { add([0].lazy, Tail.new).to_a }
t("sub + next_values") { e = add([0].lazy, Tail.new); [e.next_values, e.next_values, e.next_values, e.next_values] }
t("sub lazy") { l = Tail.new.lazy; l.to_a }
add([0].lazy, Tail.new).each { |*a| p a }
t("sub flat_map") { [0].lazy.flat_map { Tail.new }.to_a }
t("sub zip") { [0, 1, 2].lazy.zip(Tail.new).to_a }
t("flat_map memo") { e = [0].lazy.flat_map { [1].lazy.each_with_object(:m) }; e.next_values }
t("flat_map lazy pair") { e = [0].lazy.flat_map { Tail.new.lazy }; [e.next_values, e.next_values, e.next_values] }
t("flat_map index") { e = [0].lazy.flat_map { [1].lazy.with_index }; e.next_values }
[0].lazy.flat_map { [1].lazy.each_with_object(:m) }.each { |*a| p a }
[0].lazy.flat_map { Tail.new.lazy }.each { |*a| p a }
[nil, 3, 1.5, "bad", false, Float::INFINITY, -Float::INFINITY].each do |s|
  t("left size #{s.inspect}") { add(Enumerator.new(-> { s }) { |y| y << 1 }.lazy, [2]).size }
end
class Src
  def initialize(n) = (@n = n; @at = 0)
  def each
    while @at < @n
      @at += 1
      yield @at
    end
  end
  include Enumerable
  def rewind
    puts "rewind"
    @at = 0
  end
end
def again(n, l)
  r = []
  begin
    r << l.next
    l.rewind
    r << l.next
  rescue StopIteration => e
    r << :stop
  end
  puts "#{n}: #{r.inspect}"
end
again("lazy", Src.new(3).lazy)
again("each_entry", Src.new(3).lazy.each_entry)
again("cycle", Src.new(3).lazy.cycle)
again("+", add(Src.new(3).lazy, [9]))
again("+ right", add([].lazy, Src.new(3)))
again("reverse_each", Src.new(3).lazy.reverse_each)
again("map", Src.new(3).lazy.map { |x| x })
again("select", Src.new(3).lazy.select { |x| true })
again("with_index", Src.new(3).lazy.with_index)
again("each_with_index", Src.new(3).lazy.each_with_index)
again("each_with_object", Src.new(3).lazy.each_with_object(0))
again("with_object", Src.new(3).lazy.with_object(0))
again("each_slice", Src.new(3).lazy.each_slice(1))
again("each_cons", Src.new(3).lazy.each_cons(1))
again("chunk_while", Src.new(3).lazy.chunk_while { false })
again("slice_when", Src.new(3).lazy.slice_when { true })
again("zip", Src.new(3).lazy.zip([1, 2, 3]))
again("take", Src.new(3).lazy.take(2))
again("uniq", Src.new(3).lazy.uniq)
again("map each_entry", Src.new(3).lazy.map { |x| x }.each_entry)
again("each_entry map", Src.new(3).lazy.each_entry.map { |x| x })
again("each_entry cycle", Src.new(3).lazy.each_entry.cycle)
