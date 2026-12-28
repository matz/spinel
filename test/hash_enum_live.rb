# A Hash's blockless Enumerator reads the Hash when it is walked, not when it is made
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue => e
  puts "#{n}: #{e.class}: #{e.message}"
end
def g(e) = [e.inspect, e.size]
t("cycle n") { h = {a: 1}; e = h.cycle(2); h[:b] = 2; [g(e), e.to_a] }
t("each_slice") { h = {a: 1}; e = h.each_slice(2); h[:b] = 2; [g(e), e.to_a] }
t("each_cons") { h = {a: 1}; e = h.each_cons(2); h[:b] = 2; [g(e), e.to_a] }
t("each_with_index") { h = {a: 1}; e = h.each_with_index; h[:b] = 2; [g(e), e.to_a] }
t("each_entry") { h = {a: 1}; e = h.each_entry; h[:b] = 2; [g(e), e.to_a] }
t("reverse_each") { h = {a: 1}; e = h.reverse_each; h[:b] = 2; [g(e), e.to_a] }
t("each") { h = {a: 1}; e = h.each; h[:b] = 2; [g(e), e.to_a] }
t("map") { h = {a: 1}; e = h.map; h[:b] = 2; [g(e), e.to_a] }
t("group_by") { h = {a: 1}; e = h.group_by; h[:b] = 2; [g(e), e.to_a] }
t("each_with_object") { h = {a: 1}; e = h.each_with_object([]); h[:b] = 2; [g(e), e.to_a] }
t("strings") { h = {"x" => "y"}; e = h.cycle(2); h["z"] = "w"; [g(e), e.to_a] }
t("ints") { h = {1 => 2}; e = h.cycle(2); h[3] = 4; [g(e), e.to_a] }
t("boxed") { h = [{a: 1}, 1].first; e = h.cycle(2); h[:b] = 2; [g(e), e.to_a] }
t("next") { h = {a: 1, b: 2}; e = h.each; h[:c] = 3; [e.next, e.peek, e.next, e.next, (e.next rescue $!.class)] }
t("rewind") { h = {a: 1}; e = h.each; x = e.next; e.rewind; h[:a] = 2; [x, e.next] }
t("delete in run") { h = {a: 1, b: 2, c: 3}; e = h.each; x = e.next; h.delete(:a); [x, e.next, e.next] }
t("delete before") { h = {a: 1, b: 2, c: 3}; e = h.each; h.delete(:a); [e.size, e.next, e.to_a] }
t("replace value") { h = {a: 1}; e = h.each; e.to_a; h[:a] = 9; [e.to_a, e.next] }
t("walk in run") { h = {a: 1, b: 2}; e = h.each; e.next; h[:a] = 5; [e.to_a, e.next] }
t("changed pair") { h = {a: 1}; e = h.each; e.to_a.each { |p| p << 7 }; e.to_a }
t("with_index") { h = {a: 1}; e = h.each.with_index(1); h[:b] = 2; [e.size, e.to_a] }
t("each block") { h = {a: 1}; e = h.each; h[:b] = 2; r = []; e.each { |k, v| r << [v, k] }; r }
t("map block") { h = {a: 1}; e = h.map; h[:b] = 2; e.with_index { |(k, v), i| [k, v, i] } }
t("select") { h = {a: 1}; e = h.select; h[:b] = 2; e.with_index { |(k, v), i| i == 1 } }
t("select each") { h = {a: 1}; e = h.select; h[:b] = 2; e.each { |k, v| v > 1 } }
t("reject") { h = {a: 1}; e = h.reject; h[:b] = 2; [e.size, e.each { |k, v| v > 1 }] }
t("each_pair") { h = {a: 1}; e = h.each_pair; h[:b] = 2; [e.inspect, e.size, e.to_a] }
t("clear") { h = {a: 1}; e = h.each_slice(1); h.clear; [e.size, e.to_a] }
t("result") { h = {a: 1}; e = h.each; e.next; begin; e.next; rescue StopIteration; $!.result; end }
t("lazy") { h = {a: 1}; e = h.each.lazy.map { |k, v| v }; h[:b] = 2; e.to_a }
t("explicit") { h = {a: 1}; e = h.to_a.cycle(2); h[:b] = 2; [e.inspect, e.to_a] }
t("strs") { h = {"a" => 1.5}; e = h.each_with_index; h["b"] = 2.5; [e.to_a, e.next] }
t("each_entry") { h = {a: 1}; e = h.each_entry; h[:b] = 2; e.map { |x| x } }
t("ewo") { h = {a: 1}; e = h.each_with_object([]); h[:b] = 2; [e.size, e.each { |(k, v), m| m << k }, e.next] }
t("ewo array") { a = [1]; e = a.each_with_object([]); a << 2; [e.size, e.to_a] }
t("cycle 0") { h = {a: 1}; e = h.cycle(0); [e.size, e.to_a] }
t("cycle next") { h = {a: 1, b: 2}; e = h.cycle(2); 5.times.map { e.next rescue $!.class } }
t("rev next") { h = {a: 1}; e = h.reverse_each; h[:b] = 2; [e.next, e.next, e.with_index.to_a] }
t("ewi block") { h = {a: 1}; e = h.each_with_index; h[:b] = 2; r = []; [e.each { |(k, v), i| r << [k, v, i] }, r] }
t("ewi map") { {a: 1, b: 2}.each_with_index.map { |(k, v), i| [k, v, i] } }
t("rev map") { {a: 1, b: 2}.reverse_each.map { |k, v| [k, v] } }
t("rev each") { h = {a: 1, b: 2}; r = []; [h.reverse_each.each { |k, v| r << v }, r] }
