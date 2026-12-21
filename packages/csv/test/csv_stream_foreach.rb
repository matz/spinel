require "csv"
require "tmpdir"

def test_basic_and_errors(path)
  begin
    CSV.foreach(path, col_sep: "") { |_| }
  rescue => e
    p e.class
  end
  File.write(path, "a,\"b,c\"\nd,e\n")
  got = []
  ret = CSV.foreach(path, quote_char: nil) { |row| got << row }
  p got
  p ret
  got = []
  CSV.foreach(path, col_sep: :",") { |row| got << row }
  p got
  p CSV.foreach(path) { |_| break 42 }
  p CSV.foreach(path) { |_| 42 }
  p CSV.foreach(path, headers: true) { |_| 42 }

  begin
    CSV.foreach(path, col_sep: nil) { |_| }
  rescue => e
    p [e.class, e.message]
  end
  File.write(path, "")
  begin
    CSV.foreach(path, col_sep: "") { |_| }
  rescue => e
    p [e.class, e.message]
  end
  begin
    CSV.foreach(path, quote_char: "''") { |_| }
  rescue => e
    p [e.class, e.message]
  end

  p CSV.foreach(path) { |_| }
  File.write(path, "a")
  got = []
  ret = CSV.foreach(path) { |row| got << row }
  p [got, ret]
end

def test_chunk_boundaries(path)
  chunk = "a,b\n" * 8192
  prefix = "a" * 32_767
  [chunk, prefix + "\r\n", prefix + "\rx", prefix + "é", "a" * 32_768 + "\n",
   chunk + "x", chunk + "a,b\n", chunk * 2, "é" * 16_384 + "x"].each do |text|
    File.write(path, text)
    count = 0
    result = CSV.foreach(path) do |_|
      count += 1
      nil
    end
    p [text.bytesize, count, result]
  end

  [prefix + "é", "a" * 32_766 + "éx",
   prefix + "€", "a" * 32_766 + "€", "a" * 32_765 + "€x",
   prefix + "\ré", prefix + "\réx", prefix + "\r€", prefix + "\r𐀀",
   prefix + "é" + "x" * 100, prefix + "é\n",
   "a" * 32_764 + "𐀀", "a" * 32_765 + "𐀀", "a" * 32_766 + "𐀀",
   prefix + "𐀀", prefix + "𐀀x"].each do |text|
    File.write(path, text)
    rows = []
    result = CSV.foreach(path) { |row| rows << row }
    p [text.bytesize, rows.size, rows.map { |r| r.map(&:bytesize) },
       rows.all? { |r| r.all?(&:valid_encoding?) }, result]
  end
end

def test_headers_and_edge_cases(path)
  chunk = "a,b\n" * 8192
  File.write(path, "h" * 32_769)
  called = false
  p [CSV.foreach(path, headers: true) { |_| called = true }, called]

  File.write(path, chunk + "\n\nx\"y\n")
  begin
    CSV.foreach(path, skip_blanks: true) { |_| }
  rescue CSV::MalformedCSVError => e
    p e.message
  end
  File.write(path, "h1\n1,2\n3,4,5,6\n")
  CSV.foreach(path, headers: true) { |row| p [row.headers, row.to_a] }

  File.write(path, "a" * 32_767 + "\r\nb,c\r\n")
  CSV.foreach(path) { |row| p row.map(&:bytesize) }
  File.write(path, "\"" + "x" * 32_766 + "\"\"y\nz\",c\nend,d\n")
  CSV.foreach(path) { |row| p [row[0][-3, 3], row[1]] }
  File.write(path, "a" * 32_767 + "é::b\nx\"y::c\n")
  CSV.foreach(path, col_sep: "::", liberal_parsing: true) do |row|
    p [row[0][-1], row[0].valid_encoding?, row[1]]
  end
end

Dir.mktmpdir("sp_csv_stream_foreach_") do |dir|
  path = File.join(dir, "sample.csv")
  test_basic_and_errors(path)
  test_chunk_boundaries(path)
  test_headers_and_edge_cases(path)
end
