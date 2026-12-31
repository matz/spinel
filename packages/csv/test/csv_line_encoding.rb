require "csv"

def show(line)
  p line.encoding.name, line.bytes, line.valid_encoding?
end

row = ["é", "x,y"]
show CSV.generate_line(row, encoding: "BINARY")
show CSV.generate_line(row, encoding: Encoding::UTF_8, force_quotes: true)
show CSV.generate_line(["\xff".b], encoding: "UTF-8")
show CSV.generate_line([], encoding: Encoding::ASCII_8BIT)
show CSV.generate_line([123], encoding: "utf-8", row_sep: "\r\n")
show row.to_csv(encoding: "ASCII-8BIT")
p row.first.encoding.name
begin
  CSV.generate_line(row, encoding: "unknown-csv-encoding")
rescue ArgumentError => e
  p e.message
end
