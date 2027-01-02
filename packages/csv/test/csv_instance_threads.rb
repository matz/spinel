# CSV.instance answers one CSV for the same data and options, in every thread.
require "csv"
data = +""
go = false
ths = 8.times.map { Thread.new { nil until go; CSV.instance(data, headers: true) } }
go = true
p ths.map { |t| t.value.object_id }.uniq.size
n = 8.times.map { |t| Thread.new { 20.times.map { |i| CSV.instance(data, col_sep: (33 + t * 10 % 7 + i).chr).object_id } } }
p n.flat_map(&:value).uniq.size
