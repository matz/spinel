# CSV::Table: row, column and mixed access modes, setting and deleting rows
# and columns, enumeration, comparison and text.
require "csv"

def tab
  CSV.parse("name,qty\nfoo,1\nbar,2\nbaz,\n", headers: true)
end

p tab, tab.by_col, tab.mode
puts CSV.parse("n\n" + (1..9).map { |i| "#{i}\n" }.join, headers: true).inspect
p tab[0..1].map(&:to_h), tab[-1]["name"], tab["qty"], tab["none"], tab[9]
t = tab
t.by_col!
p t.mode, t[1], t["name"], t.size
t.each { |h, col| p h, col }
p t.by_row!.mode, t[1].to_h, t.by_col_or_row!.mode
begin
  tab.by_row["name"]
rescue TypeError => e
  puts e.class
end

t = tab
t["name"] = "x"
t["qty"] = [7, 8]
t["new"] = 0
t[1] = ["p", "q", "r"]
t[2] = CSV::Row.new(["name", "qty"], %w[s t])
puts t.to_s
p t.headers
t = tab.by_col
t[1] = 5
puts t.to_csv

t = tab
t << ["k", 4] << CSV::Row.new(["name"], ["m"])
t.push(["l", 5], ["n", 6])
p t.size, t.to_a
p t.delete(0).to_h, t.delete("name"), t.delete(0, 1).map(&:to_h), t.to_a
p tab.delete("name", "qty")
puts tab.delete_if { |r| r["qty"].nil? }.to_s
puts tab.by_col!.delete_if { |h, _col| h == "name" }.to_s

p tab.each.next.to_h, tab.each.size, tab.by_col.each.to_a
p tab.count, tab.count { |r| r["qty"] }, tab.first.to_h, tab.first(2).size, tab.map { |r| r["name"] }
p tab.values_at(0, 2).map(&:to_h), tab.values_at(0..1).size, tab.values_at("qty", "name"), tab.by_col.values_at(1)
p tab.dig(0, "name"), tab.dig("name", 1), tab.dig(9, 1)
p tab == tab, tab == tab.map { |r| r }, tab == 1, tab == tab.by_col.delete_if { |h, _c| h == "qty" }

puts tab.to_csv(write_headers: false), tab.to_csv(col_sep: ";", limit: 1), tab.to_csv(limit: -2), tab.to_s(limit: 0)

row = CSV::Row.new(["a", "b"], [1, 2])
p CSV::Table.new([row, row]).to_a, CSV::Table.new([]).headers
p CSV::Table.new([], headers: ["q"]).headers, CSV::Table.new([], headers: ["q"]).to_s
source = tab
source["extra"] = 1
p source.headers, source["extra"], source.map(&:to_h)
