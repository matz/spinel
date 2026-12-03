# Writing with headers: and write_headers: across CSV.generate, CSV.open,
# and CSV.new, including Array, Hash, and CSV::Row inputs, String and Symbol
# headers, quoting options, and CSV#headers / CSV#write_headers?.
require "csv"

# Basic Array headers + write_headers: true
p CSV.generate(headers: ["name", "age"], write_headers: true) { |csv|
  csv << ["Alice", 30]
  csv << ["Bob", 25]
}

# Empty block still emits the header row
p CSV.generate(headers: ["name", "age"], write_headers: true) { |_csv| }

# write_headers: false or omitted emits no header row
p CSV.generate(headers: ["name", "age"], write_headers: false) { |csv| csv << ["Alice", 30] }
p CSV.generate(headers: ["name", "age"]) { |csv| csv << ["Alice", 30] }

# Dynamic write_headers boolean
[true, false].each do |flag|
  p CSV.generate(headers: ["k", "v"], write_headers: flag) { |csv| csv << [1, 2] }
end

# write_headers: true without explicit headers writes no header row
p CSV.generate(write_headers: true) { |csv| csv << ["Alice", 30] }
p CSV.generate(headers: false, write_headers: true) { |csv| csv << ["Alice", 30] }
p CSV.generate(headers: true, write_headers: true) { |csv| csv << ["Alice", 30] }
p CSV.generate(headers: :first_row, write_headers: true) { |csv| csv << ["Alice", 30] }

# String headers (parsed with col_sep / quote_char), empty string, empty array, symbols
p CSV.generate(headers: "a,b", write_headers: true) { |csv| csv << [1, 2] }
p CSV.generate(headers: "a;\"b;c\"", col_sep: ";", write_headers: true) { |csv| csv << [1, 2] }
p CSV.generate(headers: "", write_headers: true) { |csv| csv << [1, 2] }
p CSV.generate(headers: [], write_headers: true) { |csv| csv << [1, 2] }
p CSV.generate(headers: [:name, :age], write_headers: true) { |csv| csv << ["Alice", 30] }

# Hash rows mapped by header order (missing keys -> empty, extra keys ignored)
p CSV.generate(headers: ["a", "b", "c"], write_headers: true) { |csv|
  csv << { "c" => 3, "a" => 1, "extra" => 9 }
}
p CSV.generate(headers: [:a, :b], write_headers: true) { |csv|
  csv << { b: 2, a: 1 }
}
p CSV.generate(headers: ["a", "b"], write_headers: false) { |csv|
  csv << { "b" => 2, "a" => 1 }
}
p CSV.generate(headers: "a,b", write_headers: true) { |csv|
  csv << { "b" => 2, "a" => 1 }
}

# Mixing Array, Hash, and CSV::Row in one stream
r = CSV::Row.new(["b", "a"], [2, 1])
p CSV.generate(headers: ["a", "b"], write_headers: true) { |csv|
  csv << ["x", "y"]
  csv << { "b" => 4, "a" => 3 }
  csv << r
}

# Quoting / separator options apply to the header row too
p CSV.generate(headers: ["a;b", "c\"d", ""], write_headers: true,
               col_sep: ";", row_sep: "\r\n", force_quotes: true) { |csv|
  csv << [1, 2, 3]
}

# Appending after an existing prefix string
p CSV.generate(+"existing\n", headers: ["a", "b"], write_headers: true) { |csv|
  csv << [1, 2]
}

# CSV.new headers / write_headers?
c1 = CSV.new(+"", headers: ["a", "b"], write_headers: true)
p [c1.string, c1.headers, c1.write_headers?]
c1 << [1, 2]
p c1.string

c2 = CSV.new("a,b\n1,2\n", headers: true)
p [c2.headers, c2.write_headers?]
c2.shift
p c2.headers

c3 = CSV.new("a,b\n1,2\n", headers: :first_row)
p c3.headers
c3.shift
p c3.headers

p CSV.new("1,2\n", headers: false).headers
p CSV.new("1,2\n", headers: "x,y").headers

# String headers and :first_row on parse / parse_line (including inferred headers)
p CSV.parse("1,2\n3,4\n", headers: "h1,h2").to_a
p CSV.parse_line("1,2\n", headers: "h1,h2").to_h
p CSV.parse("a,b\n1,2\n", headers: :first_row).headers
p CSV.parse("a,b\n1,2\n", headers: "").map(&:to_h)
p CSV.parse_line("a,b\n1,2\n", headers: true).to_h
p CSV.parse_line("a,b\n1,2\n", headers: :first_row).to_h
p CSV.parse_line("a,b\n1,2\n", headers: "").to_h
p CSV.parse_line("a,b\n", headers: true)
p CSV.parse_line("a,b\n1,2\n", headers: true, converters: :integer).to_h

c_empty = CSV.new("a,b\n1,2\n", headers: "")
p c_empty.shift.to_h
p c_empty.headers

# Empty shift on headers: true does not block later Array -> Hash writer inference
c_empty_rw = CSV.new(+"", headers: true)
p [c_empty_rw.shift, c_empty_rw.headers]
c_empty_rw << ["a", "b"]
p c_empty_rw.headers
c_empty_rw << { "b" => 2, "a" => 1 }
p c_empty_rw.string

# CSV::Row first under headers: true sets writer headers from a copy of its fields
p CSV.generate(headers: true) { |csv|
  row = CSV::Row.new(["x", "y"], ["a", "b"])
  csv << row
  row[0] = "changed"
  csv << { "b" => 2, "a" => 1 }
}

# First written Array sets headers for later Hash rows when headers: true or ""
p CSV.generate(headers: true) { |csv|
  csv << ["a", "b"]
  csv << { "b" => 2, "a" => 1 }
}
p CSV.generate(headers: true, write_headers: true) { |csv|
  csv << ["a", "b"]
  csv << { "b" => 2, "a" => 1 }
}
p CSV.generate(headers: "") { |csv|
  csv << ["a", "b"]
  csv << { "b" => 2, "a" => 1 }
}
begin
  CSV.generate(headers: :first_row) { |csv|
    csv << ["a", "b"]
    csv << { "b" => 2, "a" => 1 }
  }
  p :unexpected
rescue NoMethodError
  p :first_row_no_header_list
end
begin
  CSV.generate { |csv| csv << { "a" => 1 } }
  p :unexpected
rescue NoMethodError
  p :no_headers_no_header_list
end

# CSV.open write round-trip with headers + write_headers
path = "csv_write_headers_roundtrip.csv"
CSV.open(path, "w", headers: ["name", "qty"], write_headers: true) do |csv|
  csv << ["apple, red", 3]
  csv << { "qty" => 5, "name" => "pear" }
end
p File.read(path)
p CSV.read(path, headers: true).map { |row| [row["name"], row["qty"]] }
File.delete(path)
