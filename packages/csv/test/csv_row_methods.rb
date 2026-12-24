# CSV::Row: lookup by header, index, range and offset, appending and deleting
# columns, iteration, comparison, pattern matching and inspect.
require "csv"

def row
  CSV::Row.new(["a", "b", "c"], [1, 2, 3])
end

twice = CSV::Row.new(["a", "x", "a"], [1, 2, 3])
p row
p CSV::Row.new([:id, nil, "é"], [1, nil, "ü"])
p row[0..1], row[-1], row[7], row["z"]
p row.field("b"), row.field(2), row.field("a", 1), twice.field("a", 1), twice.field(1, 1), row.field(0..1)
p row.index("b"), row.index("z"), twice.index("a", 1)
p row.member?("a"), row.member?(1), row.key?("b"), row.has_key?("z"), row.include?("c"), row.header?("c")
p row.field?(2), row.field?(9), row.field_row?, row.header_row?
p row.fetch("a"), row.fetch("z", 0), row.fetch("z") { |h| h * 2 }
begin
  row.fetch("z")
rescue KeyError => e
  puts e.message
end
p row.fields("a", "c"), row.fields(0, 1), row.fields("a".."b"), row.fields(0...1), twice.fields(["a", 1])
p row.values_at("b", 2)

r = row
r["a"] = 9
r["z"] = 8
r[1] = 7
r[5] = 6
p r, r.size
r = row
r << 4 << ["d", 5] << { "e" => 6 }
r.push(7, ["f", 8])
p r, r["e"]
p r.delete("b"), r.delete(0), r.delete("none"), r.delete(50), r, r["c"]
p row.delete_if { |_h, v| v > 1 }
p row.delete_if.class

row.each_pair { |h, v| print h, v, " " }
puts
p row.each.to_a, row.each_pair.next, row.each.size
p row.map { |h, v| "#{h}#{v}" }
p row.to_ary, row.empty?, CSV::Row.new([], []).empty?
one, two = *row
p one, two

copy = row
other = copy.dup
other["a"] = 100
other << ["n", 1]
p copy, other
live = row
live.fields << 5
p live

p row == row, row == [["a", 1], ["b", 2], ["c", 3]], row == 1, row == twice
p CSV::Row.new(["h"], [{ k: [5, 6] }]).dig("h", :k, 1), row.dig("zz", 1)
begin
  row.dig("a", 1)
rescue TypeError => e
  puts e.message
end
puts row.to_csv(col_sep: ";"), row.to_s(force_quotes: true)
case CSV::Row.new([:id, :name], [1, "n"])
in { id: Integer => id, name: }
  p id, name
end
case row
in [first, *rest]
  p first, rest
end
CSV.parse("k,v\nx,1\ny,2\n", headers: true).each { |rw| p rw, rw.key?("k") }
