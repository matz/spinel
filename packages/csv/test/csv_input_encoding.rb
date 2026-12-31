require "csv"

text = +"é,x\n"
csv = CSV.new(text, encoding: "BINARY")
p csv.encoding.name, csv.string.equal?(text), csv.shift.first.encoding.name
p text.encoding.name
p CSV.parse(text.freeze, encoding: Encoding::BINARY).first.first.encoding.name
p CSV.parse_line(" é ,x", encoding: "ASCII-8BIT", strip: true).first.encoding.name
p CSV.parse_line("é,x".b, encoding: "UTF-8").first.encoding.name
p CSV.new(text, encoding: nil).string.equal?(text)
begin
  CSV.parse_line("a,b", encoding: "missing")
rescue ArgumentError => e
  puts e.message
end
