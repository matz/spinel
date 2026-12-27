# frozen_string_literal: true
# Regression test for emit_call_io_arms refactoring:
# - IO#<< roots the IO handle across allocating/GC-triggering RHS (both typed and RK_BOXED)
# - each_line (block, enumerator, limit-0 ArgumentError), each_byte, each_char, each_codepoint, readlines

class GcChunk
  def initialize(text)
    @text = text
  end
  def to_s
    GC.start
    Array.new(150) { |i| "pad_#{i}" }
    GC.start
    @text
  end
end

def poly_chunk(flag, text)
  GC.start
  Array.new(100) { |i| "alloc_#{i}" }
  flag ? GcChunk.new(text) : text
end

r, w = IO.pipe
w << GcChunk.new("alpha\n") << poly_chunk(true, "beta\ngamma\n") << poly_chunk(false, "delta\n")
w.close

lines = []
r.each_line("\n", 4, chomp: true) { |l| lines << l }
r.close
p lines

r2, w2 = IO.pipe
w2.puts("one", "two")
w2.printf("%s=%d\n", "n", 3)
w2.close
p r2.each_line(chomp: true).to_a
r2.close

r3, w3 = IO.pipe
w3.write("ab")
w3.close
bytes = []
r3.each_byte { |b| bytes << b }
r3.close
p bytes

r4, w4 = IO.pipe
w4.write("xy")
w4.close
chars = []
r4.each_char { |c| chars << c }
r4.close
p chars

r5, w5 = IO.pipe
w5.write("AB")
w5.close
cps = []
r5.each_codepoint { |cp| cps << cp }
r5.close
p cps

r6, w6 = IO.pipe
w6.puts("p", "q")
w6.close
p r6.readlines(chomp: true)
r6.close

r7, w7 = IO.pipe
w7.write("hi\n")
w7.close
begin
  r7.each_line(0) { |_| }
rescue ArgumentError => e
  puts "limit0: #{e.class}"
ensure
  r7.close
end
