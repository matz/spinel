# converters: and header_converters: take a name, a lambda of one or two
# arguments, or an Array of them, and names a program adds to the tables.
require "csv"

src = "Name,Qty Left,Price!\nfoo,1,2.5\nbar,,0x10\n"
p CSV.parse(src, converters: [:integer, :float])
p CSV.parse(src, converters: [:numeric])
p CSV.parse(src, converters: :all)
p CSV.parse(src, converters: ->(f) { f && f.upcase })
p CSV.parse(src, headers: true, converters: ->(f, info) { [f, info.index, info.line, info.header] }).map(&:to_h)
p CSV.parse(src, converters: [:integer, ->(f) { f.is_a?(String) ? f + "!" : f }])
p CSV.parse("1,x", converters: [])

p CSV.parse(src, headers: true, header_converters: :symbol).map(&:to_h)
p CSV.parse(src, headers: true, header_converters: :downcase).headers
p CSV.parse(src, headers: true, header_converters: :symbol_raw).headers
p CSV.parse(src, headers: true, header_converters: [:downcase, ->(h) { h.tr(" ", "-") }]).headers
p CSV.parse(src, headers: true, header_converters: ->(h, info) { "#{info.index}:#{h}" }).headers
p CSV.parse("1,2", headers: ["A", nil], header_converters: :symbol).first.to_h
p CSV.parse("1,2", headers: "A,B", header_converters: :symbol).first.to_h
p CSV.parse_line("1,2", headers: "A,B", header_converters: :symbol, converters: :integer).to_h
CSV.parse(src, headers: true, header_converters: :symbol, converters: :numeric) { |r| p r[:qty_left] }

CSV::Converters[:money] = ->(f) { f.is_a?(String) && f.start_with?("$") ? f[1..].to_i : f }
CSV::Converters[:cash] = [:money, :integer]
CSV::HeaderConverters[:shout] = ->(h) { h.upcase }
p CSV.parse("$5,6,x", converters: :cash)
p CSV.parse("a\n1", headers: true, header_converters: :shout).headers
p CSV::Converters.key?(:integer), CSV::Converters[:integer].call("12"), CSV::Converters[:integer].call("z")
begin
  CSV.parse("1", converters: :nope)
rescue NoMethodError => e
  puts e.message
end

path = "/tmp/spinel_csv_conv_#{Process.pid}.csv"
File.write(path, src)
CSV.foreach(path, headers: true, header_converters: :symbol, converters: :numeric) { |r| p r.to_h }
p CSV.read(path, headers: true, header_converters: :downcase, converters: [:float]).map(&:to_h)
CSV.open(path, headers: true, header_converters: :symbol) { |c| p c.shift.to_h }
File.delete(path)

c = CSV.new(src, headers: true)
c.convert(:integer)
c.convert { |f| f.is_a?(String) ? "<#{f}>" : f }
c.header_convert(:symbol)
c.header_convert { |h| h.to_s }
c.each { |r| p r.to_h }
c = CSV.new("1,\"a\nb\"\n\n2,c", converters: ->(f, i) { "#{f}@#{i.line}" })
p c.shift, c.shift, c.shift, c.shift
