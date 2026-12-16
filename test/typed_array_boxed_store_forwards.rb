# A typed array (an Array of Integers, of Floats, of Strings) that a store
# of another kind reaches through a boxed holder becomes a general Array
# where it stands: every other boxed holder of it sees the store, and is
# the same object. (The store used to land in a copy written back to the
# one slot it named, and the other holders went on reading the old array.)
def any(i) = ["z", :q, 1.5, nil, 7][i]
def t(n)
  v = yield
  puts "#{n}: #{v.inspect}"
rescue => e
  puts "#{n}: #{e.class}: #{e.message}"
end
tbl = ["ab".bytes, "cd".bytes]
h = { t: tbl }
row = [h[:t][0], 1]
h[:t][0][1] = any(0)
r = row[0]
t(1) { [h[:t], row[0], tbl] }
t(2) { [r.length, r.size, r.first, r.last, r[0], r[1], r[-1], r.at(1), r.fetch(1), r.dig(1), r.values_at(0, 1)] }
t(4) { [r.to_a, r.dup, r.clone, r.reverse, r.rotate, r.compact, r.flatten, r.uniq, r.take(1), r.drop(1), r.first(1), r.last(1)] }
t(5) { [r.inspect, r.to_s, r.join("-"), r.hash == h[:t][0].hash, r == h[:t][0], r.eql?(h[:t][0]), r.equal?(h[:t][0]), r.object_id == h[:t][0].object_id] }
t(6) { [r.map { |x| x.class }, r.select { |x| x.is_a?(String) }, r.reject { |x| x.is_a?(String) }, r.find { |x| x == "z" }, r.each_with_index.to_a, r.zip([1, 2]), r.partition { |x| x.is_a?(Integer) }] }
t(7) { o = []; r.each { |x| o << x }; r.each_with_index { |x, i| o << i }; r.reverse_each { |x| o << x }; for x in r do o << x end; o }
t(8) { [r + [1], [1] + r, r * 2, r - [97], r & ["z"], r | [5], r <=> [97, "z"], [r].flatten, [*r], r.sort_by(&:to_s), r.min_by(&:to_s), r.group_by(&:class)] }
t(9) { a, b = r; x, *y = r; [a, b, x, y, r.class, r.is_a?(Array), Array === r, r.respond_to?(:each), r.instance_of?(Array), r.kind_of?(Enumerable)] }
t(10) { case r when Array then "arr" else "other" end }
t(11) { case r; in [Integer => a, String => b]; [a, b]; else; "nomatch"; end }
t(12) { "#{r}" + r.to_s + (r.to_a * ",") + format("%s", r) + r.pack("CA") }
t(13) { [Marshal.load(Marshal.dump(r)), r.to_enum.next, r.each_slice(1).to_a, r.each_cons(2).to_a, r.cycle.first(3), r.lazy.map { |x| x }.first(2), r.sum { |x| x.is_a?(Integer) ? x : 0 }, r.inject([]) { |m, x| m << x }] }
t(14) { r << 5; r.push(any(1)); r.unshift(0); r.insert(1, any(3)); r.concat([8]); [r, h[:t][0], r.pop, r.shift, r.delete_at(0), r.delete("z"), h[:t][0]] }
t(15) { r[0] = any(2); r[5] = 1; r.fill(7, 0, 1); [r, h[:t][0]] }
t(16) { r.map! { |x| x.to_s }; r.reverse!; r.compact!; r.select! { |x| x != "" }; r.sort!; r.uniq!; [r, h[:t][0], r.length] }
t(17) { r.replace([1, "k"]); r.clear if false; [r, h[:t][0], r.freeze.frozen?, h[:t][0].frozen?] }
t(18) { h[:t][0] << 1 }
t(19) { def take(a) = a.size; def each2(a) = a.map { |x| x }; [take(r), each2(r), h.values.first.first, tbl.first, tbl[0][1], tbl.map(&:size), tbl.flatten, tbl.transpose.size > 0] }

# an Array of Floats and of Strings, each with two boxed holders
g = { f: [1.5, 2.5].map { |x| x * 2 }, s: "a b".split, o: 1 }
al = [g[:f], g[:s], 0]
t(20) { g[:f][1] = any(1); [g[:f], al[0], al[0].equal?(g[:f])] }
t(21) { g[:s][0] = any(4); [g[:s], al[1], al[1].equal?(g[:s])] }
t(22) { al[0] << 2.5; al[0].push(any(0)); al[1].unshift(any(2)); [g[:f], g[:s], al[0].size, al[1].size] }
t(23) { [al[0].map { |x| x.class }, al[1].reverse, al[0] == g[:f], al[1].hash == g[:s].hash] }
