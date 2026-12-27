# each answer is taken as it is given: copied, converted or compared before the source goes on, which is answered nil
def out(e) = (e.next; :more) rescue ($!.is_a?(StopIteration) ? $!.result : $!.class)
a = [1]
w = [0, 0].each.flat_map
w.next; w.feed(a); w.next; a[0] = 2; w.feed([])
p out(w)
k = +"a"
w = [0, 1].each.group_by
w.next; w.feed(k); w.next; k.replace("b"); w.feed(k)
p out(w)
class Pair; def to_ary = [7, 8]; end
w = [0].each.flat_map
w.next; w.feed(Pair.new)
p out(w)
w = [1, 2, 3].each.min_by
w.next; w.feed(1); w.next; w.feed(nil)
p out(w)
answers = Enumerator.new { |y| a = y.yield(1); y << (a.nil? ? 2 : 99) }
w = answers.group_by; w.next; w.feed(:a); p w.next
w = answers.each_entry; w.next; w.feed(:a); p w.next
# with_index and each run the source as they go
p (1..).each.group_by.with_index { |x, i| break x if i > 2; x }
p (1..).each.min_by.each { |x| break x if x > 3; x }
p [3, 1, 2].each.minmax_by.with_index { |x, i| -x }, [3, 1, 2].each.partition.with_index { |x, i| i > 0 }
# each_entry packs several values, and answers its Enumerator
two = Enumerator.new { |y| y.yield(1, 2) }
two.each_entry.each { |x| p x }
p two.each_entry.next, two.each_entry.with_index { |x, i| x }.equal?(two)
# a key is grouped as it is given, and an answer that raises ends the source's run
k = [1]
w = [0, 1].each.group_by
w.next; w.feed(k); w.next; k[0] = 2; w.feed([2])
p((w.next rescue $!.result.values))
ends = Enumerator.new do |y|
  y << 1
  y << 2
ensure
  puts "ensure"
end
class NoAry; def to_ary = 5; end
w = ends.min_by
w.next; w.feed(1); w.next; w.feed(nil)
begin; w.next; rescue ArgumentError => e; puts e.message; end
w = ends.flat_map
w.next; w.feed(NoAry.new)
begin; w.next; rescue TypeError => e; puts e.message; end
p w.next
