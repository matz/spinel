# A block that changes the Hash it walks: a new key raises, and a delete does
# not make the walk skip an entry.
def t(label)
  h = { a: 1, b: 2, c: 3, d: 4 }
  seen = []
  r = begin
    yield h, seen
  rescue RuntimeError => e
    e.message
  end
  h[:after] = 0
  puts "#{label}: #{r.inspect} #{seen.inspect} #{h.inspect}"
end

%i[each each_pair each_key each_value map flat_map any? all? none? find count each_with_index each_entry
   sort_by min_by group_by partition sum filter_map transform_keys transform_values! select! reject!
   delete_if keep_if select reject transform_values reverse_each].each do |m|
  t("#{m} add") { |h, seen| h.public_send(m) { |x| seen << x; h[:"n#{h.size}"] = 1 if h.size < 7; 1 } }
end
%i[each each_key each_value map select! delete_if each_with_index reverse_each].each do |m|
  t("#{m} delete") { |h, seen| h.public_send(m) { |x| seen << x; h.delete(h.keys.first) } }
  t("#{m} shift") { |h, seen| h.public_send(m) { |x| seen << x; h.shift; true } }
end

t("store in place") { |h, _| h.each { |k, _| h[k] = 5 } }
t("merge!") { |h, _| h.each { h.merge!({ z: 1 }) } }
t("replace") { |h, _| h.each { h.replace({ z: 1 }) } }
t("rehash") { |h, _| h.each { h.rehash } }
t("compare_by_identity") { |h, _| h.each { h.compare_by_identity } }
t("compact!") { |h, seen| h[:a] = h[:b] = nil; h.each { |k, _| seen << k; h.compact! } }
t("clear") { |h, seen| h.each { |k, _| seen << k; h.clear } }
t("default proc") { |h, _| h.default_proc = ->(x, k) { x[k] = 1 }; h.each { h[:q] } }
t("nested") { |h, seen| h.each { |k, _| h.each { |j, _| seen << [k, j]; h.delete(j) if j == k } } }
t("after an inner walk") { |h, _| h.each { h.each { }; h[:z] = 1 } }
t("a copy") { |h, _| h.each { h.dup[:z] = 1 }.size }

# the walk ends with a break, a raise, a throw and a return
t("break") { |h, _| h.each { break }; h[:z] = 1 }
t("raise") { |h, _| begin; h.each { raise "x" }; rescue RuntimeError; end; h[:z] = 1 }
t("throw") { |h, _| catch(:q) { h.each { throw :q } }; h[:z] = 1 }
def leave(h) = h.each { return 1 }
t("return") { |h, _| leave(h); h[:z] = 1 }
t("last slice") { |h, seen| h.each_slice(3) { |x| seen << x; h[:z] = 1 if x.size == 1 }.size }
t("sort") { |h, _| h.sort { |a, b| h[:z] = 1; a <=> b }.size }

# a walk that a Fiber holds, and one in another thread
h = { a: 1, b: 2, c: 3 }
seen = []
f = Fiber.new { h.each { |k, _| seen << k; Fiber.yield }; :done }
f.resume
h.delete(:a)
h.delete(:b)
f.resume
p seen, f.resume
h[:z] = 1
p h
t("to_h") { |h, seen| h.to_h { |k, v| seen << k; h[:z] = 1; [k, v] } }
