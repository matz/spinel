# Dir.mktmpdir's errors name the path as mkdir's do, a block that removed the
# directory itself raises, and max_try: 0 tries once.
require "tmpdir"

def nm(s) = s.gsub(/\d{8}-\d+-\w+/, "N")

def made(prefix, parent)
  Dir.mktmpdir(prefix, parent) { |d| puts nm(d) }
rescue => e
  puts "#{e.class}: #{nm(e.message)}"
end

def removed_by_block
  Dir.mktmpdir("a", ".") { |d| Dir.rmdir(d) }
rescue => e
  puts "#{e.class}: #{nm(e.message)}"
end

def options
  Dir.mktmpdir(["a", ".x"], ".", max_try: 0) { |d| puts nm(d), File.stat(d).mode.to_s(8) }
end

def bad_prefix
  Dir.mktmpdir(1)
rescue => e
  puts "#{e.class}: #{e.message}"
end

top = Dir.mktmpdir
Dir.chdir(top)
File.write("file.txt", "")
made("a/b", ".")
made("a", "nope")
made("a", "file.txt")
made("a", "")
removed_by_block
options
bad_prefix
p Dir.children(".")
Dir.chdir("/")
FileUtils.remove_entry(top)
