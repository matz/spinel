require "pathname"
require "tmpdir"

Dir.mktmpdir("dir-scan") do |dir|
  File.write(File.join(dir, "file"), "")
  File.write(File.join(dir, ".hidden"), "")
  Dir.mkdir(File.join(dir, "subdir"))
  File.symlink("subdir", File.join(dir, "link"))
  File.symlink("missing", File.join(dir, "dangling"))

  p Dir.respond_to?(:scan)
  p Dir.scan(Pathname.new(dir)).sort
  entries = []
  result = Dir.scan(dir, encoding: "US-ASCII") do |entry, type|
    entries << [entry, type, entry.encoding.name]
  end
  p result, entries.sort
  p Dir.scan(dir, encoding: "ASCII-8BIT").first.first.encoding.name

  p(Dir.scan(dir) do |entry|
    break entry.class
  end)
  begin
    Dir.scan(dir) { raise "stop" }
  rescue RuntimeError => error
    p error.message
  end
  p Dir.scan(dir).size

  begin
    Dir.scan(File.join(dir, "missing"))
  rescue Errno::ENOENT => error
    p error.class
  end
  begin
    Dir.scan(dir, other: true)
  rescue ArgumentError => error
    p [error.class, error.message]
  end
  begin
    Dir.scan(dir, encoding: "UTF-8", other: 1, more: 2)
  rescue ArgumentError => error
    p error.message
  end
  begin
    Dir.scan(other: true)
  rescue ArgumentError => error
    p error.message
  end
  begin
    Dir.scan(dir, encoding: "ISO-8859-1") { raise "not reached" }
  rescue NotImplementedError => error
    p error.message
  end

  File.write(File.join(dir, "subdir", "\u00e9"), "")
  p Dir.scan(File.join(dir, "subdir"), encoding: "US-ASCII").first.first.encoding.name
  p Class.new(Dir).scan(File.join(dir, "subdir"))
end
