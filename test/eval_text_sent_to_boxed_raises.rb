# spinel: not-cruby
# `send(:eval, src)` on a boxed receiver cannot run in a compiled program.
src = ARGV.empty? ? "1 + 1" : "2"
x = [self, 1][ARGV.size]
begin
  x.__send__(:eval, src)
rescue NotImplementedError
  puts "NotImplementedError"
end
