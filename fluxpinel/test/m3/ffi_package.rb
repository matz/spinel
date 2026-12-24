# A package on $LOAD_PATH with C files of its own, the `sources` of its spin.toml
require "tmpdir"
root = File.realpath(Dir.mktmpdir)
File.write("#{root}/spin.toml", <<~TOML)
  [package]
  name = "tinyc"
  version = "0.1.0"
  sources = [
    "one.c",      # with a header of the package
    "native/*.c",
  ]

  [native]
  libs = []
TOML
Dir.mkdir("#{root}/native")
File.write("#{root}/tiny.h", "#define TINY 40\nint tiny_two(void);\n")
File.write("#{root}/one.c", "#include \"tiny.h\"\nstatic int own(void) { return TINY; }\nint tiny_sum(int n) { return own() + tiny_two() + n; }\n")
File.write("#{root}/native/two.c", "#include \"tiny.h\"\nstatic int own(void) { return 2; }\nint tiny_two(void) { return own(); }\n")
File.write("#{root}/left_out.c", "#error not in sources\n")
File.write("#{root}/tinyc.rb", <<~RUBY)
  module TinyC
    ffi_func :tiny_sum, [:int], :int
    ffi_func :tiny_absent, [], :int
  end
RUBY
$LOAD_PATH.unshift(root)
require "tinyc"
p TinyC.tiny_sum(1), TinyC.tiny_sum(2)
begin
  TinyC.tiny_absent
rescue NotImplementedError => e
  puts e.message
end
require "fileutils"
FileUtils.rm_rf(root)
