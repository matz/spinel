# The value #feed leaves for a step of a blockless walk over an Array, a Hash or a Range is the block's answer to it
def t(n, e, *feeds)
  feeds.each { |f| e.next; e.feed(f) }
  e.next
  puts "#{n}: more"
rescue StopIteration => x
  puts "#{n}: #{x.result.inspect}"
rescue => x
  puts "#{n}: #{x.class}: #{x.message}"
end
t("map", [1, 2, 3].map, :a, :b, :c)
t("select", [1, 2, 3].select, true, false, 1)
t("reject", [1, 2, 3].reject, true, false, 1)
t("flat_map", [1, 2].flat_map, [1, 2], 3)
t("filter_map", [1, 2].filter_map, nil, 3)
t("group_by", [1, 2, 3].group_by, :x, :y, :x)
t("partition", [1, 2, 3].partition, true, false, true)
t("sort_by", [1, 2, 3].sort_by, 3, 2, 1)
t("min_by", [1, 2, 3].min_by, 3, 1, 2)
t("max_by", [1, 2, 3].max_by, 3, 1, 2)
t("minmax_by", [1, 2, 3].minmax_by, 3, 1, 2)
t("find", [1, 2, 3].find, false, 5)
t("find_index", [1, 2, 3].find_index, false, 5)
t("take_while", [1, 2, 3].take_while, true, false)
t("each", [1, 2].each, 7, 8)
t("each_with_index", [1, 2].each_with_index, 7, 8)
t("hash map", {a: 1, b: 2}.map, :x, :y)
t("hash select", {a: 1, b: 2}.select, false, true)
t("hash min_by", {a: 1, b: 2}.min_by, 4, 3)
t("range map", (1..2).map, :x, :y)
t("map.with_index", [1, 2].map.with_index, :x, :y)
t("each_with_index.map", [1, 2].each_with_index.map, :x, :y)
t("gen map", Enumerator.new { |y| y << 1; y << 2 }.map, :x, :y)
e = [1, 2].map
e.next; e.next
begin; e.next; rescue StopIteration; p $!.result; end
e = [1, 2].map
e.next; e.feed(:q)
begin; e.feed(:r); rescue TypeError; p $!.message; end
p e.peek, e.next
begin; e.next; rescue StopIteration; p $!.result; end
e = [1, 2].map
e.next; e.feed(:q); e.rewind; e.next; e.next; e.feed(:z)
begin; e.next; rescue StopIteration; p $!.result; end
begin; e.next; rescue StopIteration; p $!.result; end
t("hash reject", {a: 1, b: 2}.reject, false, true)
t("hash find_all", {a: 1, b: 2}.find_all, false, true)
t("hash select unfed", {a: 1}.select)
e = {a: 1}.select; e.next
begin; e.next; rescue StopIteration; p $!.result; end
t("hash map.with_index", {a: 1, b: 2}.map.with_index, :x, :y)
t("select.with_index", [5, 6].select.with_index(1), nil, 1)
t("flat_map.each_with_index", [5, 6].flat_map.each_with_index, [1], 2)
t("range select", (1..3).select, 1, nil, 1)
t("str range", ("a".."c").map, 1, nil, 1)
t("struct", Struct.new(:a, :b).new(1, 2).map, 1, 2)
t("sort_by mixed", [1, 2].sort_by, 1, "a")
t("each_with_object", [1, 2].each_with_object([]), 5, 6)
t("reverse_each", [1, 2].reverse_each, 5, 6)
t("each_slice", [1, 2].each_slice(1), 5, 6)
