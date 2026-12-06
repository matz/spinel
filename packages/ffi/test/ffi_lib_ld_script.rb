# spinel: linux
# spinel: not-cruby -- needs the ffi gem; the .rb.expected is CRuby 4.0.10 with ffi 1.17.4 on Linux aarch64
# Use /proc/self/cwd for absolute linker-script paths when TMPDIR has spaces.
require "ffi"
require "tmpdir"

module Stub
  extend FFI::Library

  def self.load_fixture
    ffi_lib "/proc/self/cwd/libsmall.so"
    attach_function :xfn, [], :int
  end
end

Dir.mktmpdir("spinel-ffi-") do |dir|
  Dir.chdir(dir) do
    File.write("stub.c", "int xfn(void) { return 42; }\n")
    system("#{ENV.fetch("CC", "cc")} -shared -fPIC -o libstub.so stub.c") or raise "cc failed"
    File.write("libsmall.so", "GROUP ( /proc/self/cwd/libstub.so )\n")
    Stub.load_fixture
    p Stub.xfn
  end
end
