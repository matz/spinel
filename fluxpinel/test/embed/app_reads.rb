# The methods of File on a path in the binary (make test-embed builds with
# EMBED_EXTRA=app=test/embed/app): the table of the binary answers, and
# never the disk. A directory is a path with a file below it. No disk has
# these paths, so CRuby has no answer: the answer is app_reads.rb.expected.
helper = "/@fluxpinel/app/sub/helper.rb"
p File.exist?(helper), File.file?(helper), File.directory?(helper), File.readable?(helper), File.writable?(helper)
p File.exist?("/@fluxpinel/app/sub"), File.file?("/@fluxpinel/app/sub"), File.directory?("/@fluxpinel/app/sub")
# a name that only starts as a directory does is no directory
p File.exist?("/@fluxpinel/app/su"), File.directory?("/@fluxpinel/app/su"), File.exist?("/@fluxpinel/app/absent.rb")
# a path with "." and ".." is the file that it names
p File.exist?("/@fluxpinel/app/sub/../sub/./helper.rb"), File.size(helper)
puts File.read(helper)
p File.read(helper, 6), File.read(helper, 6, 7), File.read(helper, nil, 50), File.read(helper, 3, 58), File.read(helper, 0, 58)
p File.binread(helper, 6).encoding
p File.readlines(helper).size, File.readlines(helper, chomp: true).first(2), File.readlines(helper, "path").size
File.foreach(helper) { |line| print line.upcase }
File.foreach("/@fluxpinel/app/sub/again.rb", chomp: true) { |line| p line.size }
IO.foreach(helper) { |line| break p(line) }
# a nil separator makes one record of the text, and an empty file has no
# record with any separator
empty = "/@fluxpinel/app/sub/empty.rb"
p File.readlines(helper, nil).size, File.size(empty), File.read(empty), File.read(empty, 1)
p File.readlines(empty), File.readlines(empty, nil)
File.foreach(empty, nil) { |line| p line }
# a read with a length is bytes
p File.read(helper, 6).encoding, File.read(helper, nil, 7).encoding, File.read(helper).encoding
# the paragraph mode leaves the newlines at the start of the file out, as
# a File reads them
para = "/@fluxpinel/app/sub/para.rb"
p File.readlines(para, ""), File.readlines(para, "", chomp: true)
File.foreach(para, "") { |record| p record }
# a binary mode makes each line a binary String
File.foreach(helper, mode: "rb") { |line| break p(line.encoding) }
File.foreach(helper, nil, mode: "rb") { |text| p text.encoding }
File.foreach(helper) { |line| break p(line.encoding) }
[-> { File.read("/@fluxpinel/app/absent.rb") }, -> { File.readlines("/@fluxpinel/app/absent.rb") },
 -> { File.read(helper, -1) }, -> { File.read(helper, 1, -1) }].each do |read|
  read.call
rescue SystemCallError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end
# a file of the disk is still a file of the disk
p File.exist?(__FILE__), File.read(__FILE__, 5)
