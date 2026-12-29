# The block methods of ENV held beside another value: a call on a value whose
# class is known at run time only raised NoMethodError for ENV, or answered a
# Hash where ENV answers itself.
ENV.replace("A" => "1", "B" => "2")

def t(l)
  r = begin; yield; rescue Exception => e; "#{e.class}: #{e.message[0, 90]}"; end
  puts "#{l} #{r.inspect}"
end

pr = proc { |k, v| }
[ENV, { "a" => "b" }].each do |x|
  t("each") { n = []; x.each { |k, v| n << k << v }; n }
  t("each1") { n = []; x.each { |kv| n << kv }; n }
  t("each ret") { x.each { |k, v| }.equal?(x) }
  t("each_pair") { n = []; x.each_pair { |k, v| n << k << v }; n }
  t("each_key") { n = []; x.each_key { |k| n << k }; n }
  t("each_value") { n = []; x.each_value { |v| n << v }; n }
  t("any?") { x.any? { |k, v| v == "2" || v == "b" } }
  t("any? 0") { x.any? }
  t("all?") { x.all? { |k, v| v == "b" } }
  t("none?") { x.none? { |k, v| v == "b" } }
  t("count") { x.count { |k, v| v == "b" } }
  t("find") { x.find { |k, v| v == "2" || v == "b" } }
  t("map") { x.map { |k, v| k + v } }
  t("flat_map") { x.flat_map { |k, v| [k, v] } }
  t("sort_by") { x.sort_by { |k, v| v } }
  t("select") { x.select { |k, v| v == "2" } }
  t("reject") { x.reject { |k, v| v == "2" } }
  t("filter_map") { x.filter_map { |k, v| k if v == "2" } }
  t("partition") { x.partition { |k, v| v == "2" } }
  t("each_with_index") { n = []; x.each_with_index { |(k, v), i| n << k << i }; n }
  t("each_with_object") { x.each_with_object([]) { |(k, v), a| a << k } }
  t("inject") { x.inject(0) { |s, (k, v)| s + 1 } }
  t("to_a") { x.to_a }
  t("min_by") { x.min_by { |k, v| v } }
  t("each_slice") { x.each_slice(1).to_a }

  # what the walks answer
  t("self each") { x.each { |k, v| }.equal?(x) }
  t("self each_pair") { x.each_pair { |k, v| }.equal?(x) }
  t("self each_key") { x.each_key { |k| }.equal?(x) }
  t("self each_value") { x.each_value { |k| }.equal?(x) }
  t("self each_entry") { x.each_entry { |k| }.equal?(x) }
  t("self each_with_index") { x.each_with_index { |k, i| }.equal?(x) }
  t("self reverse_each") { x.reverse_each { |k| }.equal?(x) }
  t("self each_slice") { x.each_slice(1) { |k| }.equal?(x) }
  t("self each_cons") { x.each_cons(1) { |k| }.equal?(x) }
  t("self &pr") { x.each(&pr).equal?(x) }
  t("self sym") { x.each_key(&:to_s).equal?(x) }
  y = x.each { |k, v| }
  t("self held") { y.equal?(x) }
  t("self noblock") { x.each.to_a }
  t("self noblock pair") { x.each_pair.to_a }
  t("self noblock wi") { x.each_with_index.map { |(k, v), i| [k, i] } }
end

# leaving a walk, and changing the environment during one
[ENV, { "A" => "1", "B" => "2" }].each do |x|
  t("break") { x.each { |k, v| break k if v == "2" } }
  t("delete in each") { n = 0; x.each { |k, v| x.delete(k); n += 1 }; [n, x.size] } if x.equal?(ENV)
  t("add in each") { x["Z"] = "9"; n = 0; x.each { |k, v| x["N#{n}"] = v; n += 1 }; [n, x.size] } if x.equal?(ENV)
  t("find_index") { x.find_index { |k, v| true } }
  t("reverse_each") { n = []; x.reverse_each { |k, v| n << k }; n }
  t("each_entry") { n = []; x.each_entry { |kv| n << kv }; n }
  t("group_by") { x.group_by { |k, v| v } }
  t("sum") { x.sum { |k, v| v.to_i } }
  t("min_by") { x.min_by { |k, v| v } }
  t("take_while") { x.take_while { |k, v| true } }
  t("zip") { x.zip([1]) }
  t("to_h") { x.to_h { |k, v| [v, k] } }
  t("each_cons") { n = []; x.each_cons(1) { |a| n << a }; n }
  t("each_slice") { n = []; x.each_slice(1) { |a| n << a }; n }
  t("cycle") { n = 0; x.cycle { |k, v| n += 1; break n if n > 4 } }
  t("uniq") { x.uniq { |k, v| 1 } }
  t("each sym") { x.map(&:first) }
  t("method") { x.each_pair { |k, v| }.class }
end

# no method of ENV's
begin
  [ENV, [3]][0].index { |k| true }
rescue NoMethodError
  puts "no index"
end
