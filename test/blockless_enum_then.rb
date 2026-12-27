# A blockless iterator's Enumerator is what then, tap and yield_self hand
# their block, whatever the receiver.
def try(name)
  puts "#{name}: #{yield.inspect}"
rescue => e
  puts "#{name}: #{e.class}: #{e.message}"
end

a = [3, 1, 2]
try("select") { a.select.then { |e| e.next } }
try("map") { a.map.then { |e| e.with_index.to_a } }
try("map each") { a.map.then { |e| e.each { |x| x * 2 } } }
try("reject each") { a.reject.then { |e| e.each { |x| x > 1 } } }
try("with_index") { a.map.then { |e| e.with_index { |x, i| x * i } } }
try("yield_self") { a.reject.yield_self { |e| e.size } }
try("tap") { a.map.tap { |e| p e.next }.class }
try("tap next") { a.map.tap { |e| e.next }.next }
try("it") { a.select.then { it.next } }
try("numbered") { a.select.then { _1.next } }
try("symbol") { a.map.then(&:size) }
pr = proc { |e| e.next }
try("proc") { a.map.then(&pr) }
try("instance_eval") { a.select.instance_eval { self.next } }
try("feed") do
  [1, 2].map.then do |e|
    e.next
    e.feed :x
    e.next
    e.feed :y
    begin
      e.next
    rescue StopIteration => s
      s.result
    end
  end
end
try("sort_by") { a.sort_by.then { |e| e.each { |x| x } } }
try("map!") { [1, 2].map!.then { |e| e.next } }
try("floats") { [1.5].map.then { |e| e.next } }
try("strings") { %w[a b].select.then { |e| e.next } }
try("mixed") { [1, "a"].reject.then { |e| e.to_a } }
try("empty") { [].map.then { |e| e.size } }
try("range") { (1..3).map.then { |e| e.next } }
try("range tap") { (1..3).select.tap { |e| p e.next }.size }
try("hash") { {a: 1}.select!.then { |e| e.next } }

def first_of(list) = list.map.then { |e| e.next }
try("parameter") { [first_of([7]), first_of(["s"])] }

# (a chain still runs its block as the iterator's)
try("chain") { a.select.with_index { |x, i| i > 0 } }
