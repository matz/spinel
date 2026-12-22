# A 15-byte line fills a 16-byte buffer with its "\n"; the last line has none.
File.write("lines.txt", "123456789012345\n" + "a" * 40 + "\n" + "tail")
p File.readlines("lines.txt")
p File.readlines("lines.txt", chomp: true)
File.open("lines.txt") do |f|
  while (line = f.gets)
    p line
  end
end
File.write("empty.txt", "")
p File.readlines("empty.txt")
File.open("empty.txt") { |f| p f.gets }
