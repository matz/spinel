# The writer's own options (write_nil_value, write_empty_value,
# write_converters, force_quotes with columns), what a row may be, and the
# short forms: generate_lines, table, filter, instance, CSV(), Array#to_csv,
# String#parse_csv.
require "csv"

def try
  p yield
rescue NoMethodError, ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

p CSV.generate(write_nil_value: "N", write_empty_value: "E") { |c| c << [nil, "", 1] }
p CSV.generate_line(["a", nil, ""], write_nil_value: "-")
p CSV.generate(write_converters: ->(f) { f.to_s + "!" }) { |c| c << [1, nil] << ["x"] }
p CSV.generate(headers: %w[a b], write_headers: true, write_converters: [->(f, i) { "#{i.index}#{i.line}#{f}" }]) { |c| c << [1, 2]; c << { "b" => 3 } }
c = CSV.new(+"", write_converters: ->(f) { f.to_i }, write_empty_value: nil)
c << ["10", ""]
p c.string

try { CSV.generate(write_converters: :integer) { |g| g << ["1"] } }

p CSV.generate(force_quotes: [1]) { |c| c << [1, 2, 3] << [nil, nil] }
p CSV.generate(headers: %w[a b], force_quotes: ["b", :a, "none"], write_headers: true) { |c| c << [1, 2, 3] }
p CSV.generate_line([1, 2], force_quotes: [0, 5])
try { CSV.generate(force_quotes: ["b"]) { |c| c << [1] } }
try { CSV.generate_line([1], force_quotes: [1.5]) }

try { CSV.generate { |c| c << 1 } }
try { CSV.generate { |c| c << nil } }
try { CSV.generate_line(nil) }
try { CSV.generate_line({ a: 1 }) }
Pair = Struct.new(:l, :r)
p CSV.generate { |c| c << (1..3) << Pair.new("x", nil) }

p CSV.generate_lines([[1, 2], [3, nil]]), CSV.generate_lines([["a", "b"]], col_sep: ";"), CSV.generate_lines([])
p [1, nil, "a,b"].to_csv, [1, 2].to_csv(col_sep: ";"), %w[a].to_csv(force_quotes: true)
p "a,b".parse_csv, "1;2".parse_csv(col_sep: ";", converters: :numeric), "".parse_csv

path = "/tmp/spinel_csv_table_#{Process.pid}.csv"
File.write(path, "First Name,n\nx,1\ny,2.5\n")
t = CSV.table(path)
p t.class, t.headers, t.map(&:to_h), CSV.table(path, converters: nil)[0].to_h
File.delete(path)

out = +""
CSV.filter("a,b\nc,d\n", out) { |r| r << "x" }
p out
out = +""
CSV.filter("a;b\nc;d\n", out, in_col_sep: ";", out_col_sep: "|", force_quotes: true) { |r| r.map!(&:upcase) }
p out
out = +""
CSV.filter("a,b\n1,2\n", out, headers: true, out_write_headers: true) { |r| r << "9" if r.is_a?(Array) }
p out

s = +"a;b"
p CSV.instance(s, col_sep: ";").equal?(CSV.instance(s, col_sep: ";")), CSV.instance(s, col_sep: ";").read
p CSV("a,b\n").read, CSV(+"") { |c| c << [1, 2]; c.string }
CSV { |c| c << ["to", "stdout"] }
