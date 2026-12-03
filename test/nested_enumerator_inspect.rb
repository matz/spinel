# An Enumerator's with_index and each_with_index take that Enumerator as
# their receiver: the inspect nests it and their each answers what its each
# answers. A Range's blockless cycle and each_entry name the Range.
p (1..3).each.each_with_index
p (1..3).map.with_index
p (1..3).map.with_index(1)
p [1].each.with_index(1)
p [1].each_with_index
p [1].each.each_with_index
p (1..3).each_with_index.with_index
p (1..3).cycle
p [1, 2].cycle
p (1..3).cycle(2)
p (1..3).each_entry

w = (1..3).each.each_with_index
p w.each { }
p w.to_a, w.size
x = [1, 2].each.with_index(1)
p x.each { }
p x.to_a
p (1..3).each_with_index.with_index.each { }
c = (1..3).cycle
p c.next, c.next, c.next, c.next
p c.first(5)
p (1..3).cycle(2).to_a
ee = (1..3).each_entry
p ee.each { }, ee.to_a

def result_of(en)
  en.next while true
rescue StopIteration => e
  e.result
end
p result_of([9, 8, 7].each.with_index)
p result_of((1..3).each.each_with_index)
p result_of((1..3).each_with_index.with_index)
