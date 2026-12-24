# Dir.mktmpdir's errors name the path as mkdir's do, a block that removed the
# directory itself raises, and max_try: 0 tries once.
require "tmpdir"
def nm(s) = s.gsub(/\d{8}-\d+-\w+/, "N")
def t(n)
  print n, " "
  r = yield
  p(r.is_a?(String) ? nm(r) : r)
rescue => e
  puts "#{e.class}: #{nm(e.message)}"
end

Dir.mktmpdir do |top|
  Dir.chdir(top) do
    File.write("file.txt", "")
    t(1) { Dir.mktmpdir("a", "nope") { |d| d } }
    t(2) { Dir.mktmpdir("a", "nope") }
    t(3) { Dir.mktmpdir("a", "file.txt") { |d| d } }
    t(4) { Dir.mktmpdir("a", ".") { |d| Dir.rmdir(d); 1 } }
    t(5) { Dir.mktmpdir("a", ".", max_try: 0) { |d| d } }
    t(6) { Dir.mktmpdir("a", "b", "c") }
    t(7) { Dir.mktmpdir(["a", ".x"], ".") { |d| [File.stat(d).mode.to_s(8), File.extname(d), Dir.children(".").size] } }
    t(8) { Dir.mktmpdir(1) }
    t(9) { Dir.mktmpdir("a", "") }
    t(10) { Dir.mktmpdir("a/b", ".") { |d| d } }
    t(11) { Dir.mktmpdir("a", ".") { |d| File.write(d + "/x", "1"); Dir.mkdir(d + "/y"); 3 } }
    t(12) { Dir.children(".") }
    t(13) { x = Dir.mktmpdir(nil, "."); Dir.rmdir(x); x }
    t(14) { Dir.mktmpdir("a", ".") { |d| raise "boom" } }
    t(15) { Dir.children(".") }
    t(16) { Dir.mktmpdir("a", ".") { |d| break 5 } }
    t(17) { Dir.children(".") }
    t(18) { Dir.mktmpdir("a", foo: 1) { |d| 6 } }
  end
end
