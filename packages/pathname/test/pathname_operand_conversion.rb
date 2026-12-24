# The operands of a Pathname's methods are paths or Strings. nil and Integer
# are a TypeError, not the name their to_s spells.
require "pathname"
require "tmpdir"

class Dirlike
  def to_path = "from/to_path"
end

def try
  p yield
rescue TypeError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

a = Pathname.new("/usr/lib/ruby.tar.gz")
try { a + nil }
try { a + 1 }
try { a / nil }
try { a.join("x", nil) }
try { a.join(1) }
try { a + Dirlike.new }
try { a.join("x", Pathname.new("y")) }
try { a.basename(nil) }
try { a.basename(".gz") }
try { a.basename(".gz", 1) }
try { a.sub_ext(nil) }
try { a.sub_ext(1) }
try { a.sub_ext(".zip") }
try { Pathname.new("a.rb/").sub_ext(".x") }
try { a.fnmatch(nil) }
try { a.fnmatch?("*.gz") }
try { a.relative_path_from(nil) }
try { a.relative_path_from("usr/../lib") }
try { Pathname.new("a").relative_path_from("/b/../c") }

Dir.mktmpdir do |dir|
  f = Pathname.new(dir) + "f"
  f.write("f")
  try { f.rename(nil) }
  p f.exist?
  try { f.rename(Pathname.new(dir) + "g") }
  p f.exist?
end
