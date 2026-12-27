# An Array taken out of a container through a call that hands its elements on,
# then given a value of another kind: the container's Array itself takes it.
# Each call has an Array of its own.
v1 = [1]
c1 = {x: v1, y: [2, 3]}
c1.dig(:x) << "dig"
p v1, c1
v2 = [1]
c2 = {x: v2, y: [2, 3]}
c2.values_at(:x).first << "values_at"
p v2, c2
v3 = [1]
c3 = {x: v3, y: [2, 3]}
c3.fetch_values(:x)[0] << "fetch_values"
p v3, c3
v4 = [1]
c4 = {x: v4, y: [2, 3]}
c4.select { |k, v| k == :x }[:x] << "select"
p v4, c4
v5 = [1]
c5 = {x: v5, y: [2, 3]}
c5.reject { |k, v| k == :y }[:x] << "reject"
p v5, c5
v6 = [1]
c6 = {x: v6, y: [2, 3]}
c6.slice(:x)[:x] << "slice"
p v6, c6
v7 = [1]
c7 = {x: v7, y: [2, 3]}
c7.except(:y)[:x] << "except"
p v7, c7
v8 = [1]
c8 = {x: v8, y: [2, 3]}
c8.to_h[:x] << "to_h"
p v8, c8
v9 = [1]
c9 = {x: v9, y: [2, 3]}
c9.compact[:x] << "compact"
p v9, c9
v10 = [1]
c10 = {x: v10, y: [2, 3]}
c10.transform_keys(&:to_s)["x"] << "transform_keys"
p v10, c10
v11 = [1]
c11 = {x: v11, y: [2, 3]}
c11.first[1] << "first"
p v11, c11
v12 = [1]
c12 = {x: v12, y: [2, 3]}
c12.to_a[0][1] << "to_a"
p v12, c12
v13 = [1]
c13 = {x: v13, y: [2, 3]}
c13.sort_by { |k, v| k }[0][1] << "sort_by"
p v13, c13
v14 = [1]
c14 = {x: v14, y: [2, 3]}
c14.delete(:x) << "delete"
p v14, c14
v15 = [1]
c15 = {x: v15, y: [2, 3]}
c15.shift[1] << "shift"
p v15, c15
v80 = [1]
c80 = {x: v80, y: [2, 3]}
c80.first(1)[0][1] << "first"
p v80, c80
v81 = [1]
c81 = {x: v81, y: [2, 3]}
c81.sort[0][1] << "sort"
p v81, c81
v82 = [1]
c82 = {x: v82, y: [2, 3]}
c82.entries[0][1] << "entries"
p v82, c82

# an Array's
v16 = [1]
c16 = [v16, [2, 3]]
c16.dig(0) << "dig"
p v16, c16
v17 = [1]
c17 = [v17, [2, 3]]
c17.values_at(0)[0] << "values_at"
p v17, c17
v18 = [1]
c18 = [v18, [2, 3]]
c18.select { |r| r[0] == 1 }[0] << "select"
p v18, c18
v19 = [1]
c19 = [v19, [2, 3]]
c19.reject { |r| r[0] == 2 }[0] << "reject"
p v19, c19
v20 = [1]
c20 = [v20, [2, 3]]
c20.sort_by { |r| r[0] }[0] << "sort_by"
p v20, c20
v23 = [1]
c23 = [v23, [2, 3]]
c23.first(1)[0] << "first"
p v23, c23
v24 = [1]
c24 = [v24, [2, 3]]
c24.last(2)[0] << "last"
p v24, c24
v25 = [1]
c25 = [v25, [2, 3]]
c25.take(1)[0] << "take"
p v25, c25
v26 = [1]
c26 = [v26, [2, 3]]
c26.drop(0)[0] << "drop"
p v26, c26
v27 = [1]
c27 = [v27, [2, 3]]
c27.slice(0, 1)[0] << "slice"
p v27, c27
v28 = [1]
c28 = [v28, [2, 3]]
c28[0, 1][0] << "[]"
p v28, c28
v29 = [1]
c29 = [v29, [2, 3]]
c29.reverse.last << "reverse"
p v29, c29
v30 = [1]
c30 = [v30, [2, 3]]
c30.rotate[1] << "rotate"
p v30, c30
v31 = [1]
c31 = [v31, [2, 3]]
c31.compact[0] << "compact"
p v31, c31
v32 = [1]
c32 = [v32, [2, 3]]
c32.uniq[0] << "uniq"
p v32, c32
v33 = [1]
c33 = [v33, [2, 3]]
c33.to_a[0] << "to_a"
p v33, c33
v34 = [1]
c34 = [v34, [2, 3]]
c34.entries[0] << "entries"
p v34, c34
v35 = [1]
c35 = [v35, [2, 3]]
c35.reverse.reject { |r| r[0] == 2 }.first << "reverse"
p v35, c35
v36 = [1]
c36 = [v36, [2, 3]]
c36.shift << "shift"
p v36, c36
v37 = [1]
c37 = [v37, [2, 3]]
c37.shift(1)[0] << "shift"
p v37, c37
v38 = [1]
c38 = [v38, [2, 3]]
c38.delete_at(0) << "delete_at"
p v38, c38
v39 = [1]
c39 = [v39, [2, 3]]
c39.pop(2)[0] << "pop"
p v39, c39
z = [1]
[[2], z].pop << "pop"
[z].sample << "sample"
p z

# merge and + hand on both operands' elements
d = [1]
e = [2]
both = {x: d}.merge({y: e})
both[:x] << "left"
both[:y] << "right"
p d, e, both
f = [1]
g = [2]
sum = [f] + [g]
sum[0] << "left"
sum[1] << "right"
p f, g, sum

# through a local, an instance variable and a block
k = [1]
picked = [k, [2, 3]].select { |r| r.size == 1 }
picked[0] << "local"
p k, picked
class Table
  def initialize(row) = @rows = [row, [2, 3]]
  def mark = @rows.select { |r| r.size == 1 }.first << "ivar"
end
l = [1]
Table.new(l).mark
p l
m = [1]
{x: m, y: [2, 3]}.select { |k2, v| k2 == :x }.each { |k2, v| v << "each" }
p m

# rows that take their own kind stay as they are
n = [[1], [2, 3]]
long = n.select { |r| r.size == 2 }
long[0] << 4
p n, long, n[1].sum
