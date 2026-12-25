# The `sources` of a package that match a file twice, and a header that changes within a second
require "tmpdir"
require "fileutils"
root = File.realpath(Dir.mktmpdir)
File.write("#{root}/spin.toml", <<~TOML)
  [package]
  name = "twicec"
  version = "0.1.0"
  sources = ["one.c", "*.c", "./one.c"]
TOML
File.write("#{root}/one.c", "#include \"n.h\"\nint twice_n(void) { return N; }\n")
File.write("#{root}/two.c", "int twice_two(void) { return 2; }\n")
File.write("#{root}/twicec.rb", <<~RUBY)
  module TwiceC
    ffi_func :twice_n, [], :int
    ffi_func :twice_two, [], :int
  end
RUBY
$LOAD_PATH.unshift(root)
at = Time.at(1_700_000_000)
[[5, 1], [6, 2], [7, 3]].each do |n, nsec|
  File.write("#{root}/n.h", "#define N #{n}\n")
  t = Time.at(at.to_i, nsec * 100_000_000, :nsec)
  File.utime(t, t, "#{root}/n.h")
  # each in a process of its own, which opens the object anew
  pid = fork do
    require "twicec"
    puts "#{TwiceC.twice_n} #{TwiceC.twice_two}"
  rescue NotImplementedError => e
    puts e.message.sub(/\(.*/m, "")
  end
  Process.wait(pid)
end
FileUtils.rm_rf(root)
