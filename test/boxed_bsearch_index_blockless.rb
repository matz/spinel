# bsearch_index with no block on a receiver known only at run time is an Enumerator over an Array, read as it is
# walked, and NoMethodError on any other value.
def y(v) = yield(v)
y("emi") { |v| v } if ARGV.size > 99
p y([1, 3, 5, 7]) { |v| v }.bsearch_index.class
p y([1, 3, 5, 7]) { |v| v }.bsearch_index.each { |v| v >= 3 }

def t
  p yield
rescue NoMethodError => e
  puts "#{e.class}: #{e.message}"
end

def go(x)
  t { x.bsearch_index.class }
  t { x.bsearch_index.inspect }
  t { x.bsearch_index.size }
  t { x.bsearch_index.each { |v| v >= 3 } }
  t { x&.bsearch_index.class }
  t { x.bsearch_index { |v| v >= 3 } }
end
go([1, 3, 5, 7])
go([1, 2.5])
go("s")
go(1..4)
go({ a: 1 })
go(nil)

x = ARGV.empty? ? [1, 3, 5, 7] : "s"
e = x.bsearch_index
x << 9
p e.each { |v| v >= 8 }

# read with no block, the search takes the upper half each time, as every answer is nil
def steps(x)
  p x.bsearch_index.next, x.bsearch_index.to_a, x.bsearch_index.first(1), x.bsearch_index.count
  e = x.bsearch_index
  p e.peek, e.next, e.next
  begin
    e.next
  rescue StopIteration => s
    p s.result
  end
  p x.bsearch_index.with_index.to_a
end
steps([1, 3, 5, 7])
steps([[2, 3.5, 9], 1][0])
p [1, 3, 5, 7].bsearch_index.next, [1, 3, 5, 7].bsearch_index.to_a
