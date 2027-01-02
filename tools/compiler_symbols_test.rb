#!/usr/bin/env ruby
# frozen_string_literal: true

require "shellwords"
require "tmpdir"
require_relative "compiler_symbols"

def rejects(pattern)
  yield
rescue RuntimeError => e
  raise unless pattern.match?(e.message)
else
  abort "expected failure matching #{pattern.inspect}"
end

def read(text, underscore = false)
  CompilerSymbols.new(%w[a.o b.o], text, underscore)
end

# GNU nm omits an undefined symbol's value, LLVM prints zeros. Some
# implementations prefix every line instead of writing object headings.
gnu = "dir/a.o:\nfn T 0 4\nobj C 8 8\nb.o:\nfn U  \nobj U\next U\n"
llvm = "a.o: fn T 0 4\na.o: obj C 8 8\nb.o: fn U 0 0\nb.o: obj U 0 0\nb.o: ext U 0 0\n"
apple = "\na.o:\n_fn T 0 0\n_obj S 8 0\n\nb.o:\n_fn U 0 0\n_obj U 0 0\n_ext U 0 0\n"
weak = "a.o:\nfn W 0 4\nobj V 8 8\nb.o:\nfn w\nobj v\next U\n"
expected = [["b.o", "fn", "a.o"], ["b.o", "obj", "a.o"], ["b.o", "ext", nil]]
[read(gnu), read(llvm), read(apple, true), read(weak)].each do |symbols|
  raise "wrong imports" unless symbols.each_reference.to_a == expected
end
raise "name mangled" unless read(gnu.gsub("fn", "_fn")).definitions.key?("_fn")
read("a.o:\nb.o:\nf T 4 4\n") # heading for an object with no externals
rejects(/no nm output/) { read("") }
rejects(/no nm output.*b.o/) { read("a.o:\nf T 4 4\n") }
rejects(/no external symbols/) { read("a.o:\nb.o:\n") }
rejects(/unexpected object/) { read(gnu + "other.o:\n") }
rejects(/unexpected nm output/) { read("before U\n" + gnu) }
rejects(/unexpected nm output/) { read(gnu + "badly formatted output\n") }
rejects(/unexpected nm type/) { read(gnu + "unusual Q 0 0\n") }
rejects(/ambiguous symbol/) { read(gnu + "fn T 4 4\n") }
rejects(/ambiguous symbol/) { read(weak + "fn W 4 4\n") }

helpers = ".refptr.shared R 0 8\n__x86.get_pc_thunk.ax T 0 4\n"
symbols = read("a.o:\n#{helpers}shared D 0 4\nb.o:\n#{helpers}shared U\n")
raise "compiler helpers" unless symbols.definitions == { "shared" => "a.o" } &&
  symbols.each_reference.to_a == [["b.o", "shared", "a.o"]]

Dir.mktmpdir do |dir|
  a, b = %w[a.o b.o].map { |file| File.join(dir, file) }
  cc = Shellwords.split(ENV["CC"].to_s.empty? ? "cc" : ENV["CC"])
  nm = ENV["NM"].to_s.empty? ? "nm" : ENV["NM"]
  { a => 'const char marker[] = ".gnu.lto_payload"; int renamed(void) { return 1; }',
    b => "extern int renamed(void); int caller(void) { return renamed(); }" }.each do |obj, body|
    source = obj.sub(/\.o\z/, ".c")
    File.write(source, body)
    _out, err, st = Open3.capture3(*cc, "-c", source, "-o", obj)
    raise err unless st.success?
  end
  raise "single-object nm" unless CompilerSymbols.read([a], nm: nm).definitions["renamed"] == "a.o"
  both = CompilerSymbols.read([a, b], nm: nm)
  raise "two-object nm" unless both.each_reference.to_a.include?(["b.o", "renamed", "a.o"])
  rejects(/duplicate/) { CompilerSymbols.read([a, a], nm: nm) }
  # A tool may print a valid subset while failing to read a later file.
  fake = File.join(dir, "nm")
  File.write(fake, "#!/bin/sh\necho 'fn T 0 4'\necho 'unreadable file' >&2\n")
  File.chmod(0o755, fake)
  rejects(/unreadable file/) { CompilerSymbols.read([a], nm: fake) }
  File.write(fake, "#!/bin/sh\nexit 1\n")
  rejects(/failed/) { CompilerSymbols.read([a], nm: fake) }
  # Same marker as the ordinary string above, now naming a section.
  source = File.join(dir, "section.c")
  File.write(source, <<~C)
    #ifdef __APPLE__
    #define SECTION "__DATA,.gnu.lto_payload"
    #else
    #define SECTION ".gnu.lto_payload"
    #endif
    int marker __attribute__((section(SECTION))) = 1;
  C
  _out, err, st = Open3.capture3(*cc, "-c", source, "-o", a)
  raise err unless st.success?
  rejects(/LTO/) { CompilerSymbols.read([a], nm: nm) }
  ["BC\xc0\xde".b, "\xde\xc0\x17\x0b".b].each do |signature|
    File.binwrite(a, signature)
    rejects(/LTO/) { CompilerSymbols.read([a], nm: nm) }
  end
end
puts "compiler-symbols-test: pass"
