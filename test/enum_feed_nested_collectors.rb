# The value #feed leaves for a step of a with_index over a blockless walk is that walk's block's answer.
def run(n, e, *feeds)
  got = []
  r = loop do
    got << e.next
    e.feed feeds.shift unless feeds.empty?
  end
  puts "#{n}: #{got.inspect} -> #{r.inspect}"
end
# a find's truthy answer ends it
run("find", [1, 2, 3].find.with_index, nil, true, nil)
run("detect", [1, 2, 3].detect.with_index(1), nil, :y)
run("find_index", [5, 6, 7].find_index.with_index, nil, true)
run("each_with_index", [1, 2, 3].find.each_with_index, true)
run("Range", (1..3).find.with_index, nil, true)
run("Hash", { a: 1, b: 2 }.find.with_index, nil, true)
run("none", [1, 2].find.with_index, nil, false)
run("twice", [1, 2, 3].find.with_index.with_index(5), nil, true)
run("map twice", [1, 2].map.with_index.with_index(5), 3, 4)
# an each_with_object answers its memo
run("memo", (1..2).each_with_object([]).with_index, :x, :y)
run("Hash memo", { a: 1 }.each_with_object([]).with_index, :x)
# a run that ended stays ended until it is rewound
e = [1, 2, 3].find.with_index
e.next
e.feed true
2.times { begin; e.next; rescue StopIteration => x; p x.result; end }
p e.to_a
e.rewind
p e.next, e.next, e.next
begin; e.next; rescue StopIteration => x; p x.result; end
e.rewind
e.next
e.feed 1
begin; e.peek; rescue StopIteration => x; p x.result; end

# a flat_map takes a fed Array's elements as the step ends, a map the Array
def change(e)
  a = [7]
  e.next
  e.feed a
  e.next
  a << 8
  e.feed []
  begin; e.next; rescue StopIteration => x; p x.result; end
end
change([1, 2].flat_map)
change((1..2).collect_concat)
change([1, 2].flat_map.with_index)
change([1, 2].map)

# a Hash that compares by identity keeps its equal keys apart
h = {}.compare_by_identity
h["y".dup] = "1"
h["y".dup] = :s
def fed(e, v)
  loop { e.next; e.feed v }
end
r = fed(h.select, true)
p r, r.size, r.compare_by_identity?
r = fed([h, 1][0].reject, nil)
p r.size, r.compare_by_identity?
