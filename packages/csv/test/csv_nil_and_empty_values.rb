# nil_value and empty_value stand for a field with nothing in it and for "",
# ahead of the converters, in each way to read.
require "csv"

p CSV.parse("a,,\"\"\n", nil_value: "N"), CSV.parse("a,,\"\"\n", empty_value: "E")
p CSV.parse(",\"\",x\n", nil_value: "1", empty_value: nil, converters: :integer)
p CSV.parse("h,\n,\"\"\n", headers: true, nil_value: 0, empty_value: 9).map(&:to_a)
p CSV.parse_line(",1", nil_value: "0", converters: :integer)
c = CSV.new("a,\n,b\n", nil_value: "-")
p c.shift, c.read
path = "/tmp/spinel_csv_nil_value_#{Process.pid}.csv"
File.write(path, "a,\n,2\n")
p CSV.read(path, nil_value: "N"), CSV.foreach(path, nil_value: 7).to_a, CSV.open(path, nil_value: "o", &:readlines)
p CSV.table(path, nil_value: "3").map(&:to_h)
File.delete(path)
begin
  CSV.parse("a", no_such: 1)
rescue ArgumentError => e
  puts e.message
end
begin
  CSV.new("a", no_such: 1, nor_this: 2)
rescue ArgumentError => e
  puts e.message
end
p CSV.parse("a,,\"\"\n1,2,3\n", headers: true, nil_value: "n", empty_value: "e").headers
p CSV.parse("1,2,3\n", headers: ["a", nil, ""], nil_value: "n", empty_value: "e").headers
p CSV.new("1,2\n", headers: "a,", nil_value: "n", header_converters: :symbol).shift.to_h
