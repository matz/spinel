# Which of the answers made from an identity-mode Hash keep the mode, as
# CRuby 4.0.10 answers.
def show(name, r)
  puts "#{name} #{r.compare_by_identity?} #{r.size}"
end
a = +"k"
b = +"k"
h = {}
h.compare_by_identity
h[a] = 1
h[b] = 2
show :dup, h.dup
show :clone, h.clone
show :select, h.select { true }
show :filter, h.filter { true }
show :reject, h.reject { false }
show :slice, h.slice(a, b)
show :except, h.except(+"z")
show :compact, h.compact
show :merge, h.merge({})
show :transform_values, h.transform_values { |v| v * 2 }
show :transform_keys, h.transform_keys { |k| k }
show :to_h, h.to_h { |k, v| [k, v] }
show :invert, h.invert
show :filter_map, h.filter_map { |k, v| [k, v] }.to_h
show :group_by, h.group_by { |k, v| v }.to_h
show :partition, h.partition { true }[0].to_h
show :sort_by, h.sort_by { |k, v| v }.to_h
show :min_by, [h.min_by { |k, v| v }].to_h
show :sum, h.to_a.to_h
show :to_a, h.to_a.to_h
g = h.dup
g[+"k"] = 3
show :dup_store, g
s = { x: 1 }.compare_by_identity
show :sym_dup, s.dup
show :sym_select, s.select { true }
show :sym_merge, s.merge({ y: 2 })
show :sym_transform_keys, s.transform_keys { |k| k }
