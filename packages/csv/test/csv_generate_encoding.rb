require "csv"

text = +"prefix\n"
result = CSV.generate(text, encoding: "BINARY") do |csv|
  p csv.encoding.name
  csv << ["é", "a,b"]
  csv << [1, 2]
  p csv.encoding.name
end
p text.equal?(result), text.encoding.name, text.bytes

out = CSV.generate(encoding: Encoding::UTF_8) { |csv| csv << ["\xff".b] }
p out.encoding.name, out.bytes, out.valid_encoding?
p CSV.generate(encoding: "ASCII-8BIT") { |csv| }.encoding.name
p CSV.generate_lines([["é"], ["a"]], encoding: "BINARY").encoding.name

out = CSV.generate(encoding: "BINARY", headers: ["é"], write_headers: true) { |csv| csv << ["v"] }
p out.encoding.name, out.bytes
