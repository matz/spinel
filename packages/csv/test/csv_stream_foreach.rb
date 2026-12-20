require "csv"
require "tmpdir"

Dir.mktmpdir("sp_csv_stream_foreach_") do |dir|
  path = File.join(dir, "sample.csv")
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
  ["\"a\"\"b\",c\n", "\"a\nb\",c\n", "\"\",c\n", "\"a\",c\n"].each do |text|
    File.write(path, text)
    p [text, CSV.foreach(path) { |_| 42 }]
  end
  File.write(path, "a,b\n")
  p CSV.foreach(path, liberal_parsing: true) { |_| 42 }
  p CSV.foreach(path, quote_char: nil, liberal_parsing: true) { |_| 42 }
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
  p CSV.foreach(path) { |_| }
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
    p [text.bytesize, count, result.nil? ? nil : result.bytesize, result == text]
  end

  [prefix + "é", "a" * 32_766 + "éx",
   prefix + "€", "a" * 32_766 + "€", "a" * 32_765 + "€x",
   prefix + "\ré", prefix + "\réx", prefix + "\r€", prefix + "\r𐀀",
   prefix + "é" + "x" * 100, prefix + "é\n",
   "a" * 32_764 + "𐀀", "a" * 32_765 + "𐀀", "a" * 32_766 + "𐀀",
   prefix + "𐀀", prefix + "𐀀x"].each do |text|
    File.write(path, text)
    result = CSV.foreach(path) { |_| 42 }
    p [text.bytesize, result.is_a?(String) ? result == text : result]
  end

  File.write(path, chunk + "x,y")
  p CSV.foreach(path) { |_| 42 }
  p CSV.foreach(path) { |row| row[0] }
  p CSV.foreach(path) { |_| false }
  p CSV.foreach(path, headers: true) { |_| 42 }
  p CSV.foreach(path, liberal_parsing: true) { |_| 42 }
  File.write(path, "h" * 32_769)
  p CSV.foreach(path, headers: true) { |_| 42 }
  [chunk + "x,y\n", chunk + "\"x,y\",z", "\"x,y\",z\n" + chunk + "x,y"].each do |text|
    File.write(path, text)
    p [text.bytesize, CSV.foreach(path) { |_| 42 }]
  end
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
