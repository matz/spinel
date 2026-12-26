# == and eql? of a Struct of the kernel that holds itself (test/kernel/app.rb)
a, b, c = FxKernel.record_ring(1), FxKernel.record_ring(1), FxKernel.record_ring(2)
def try
  p yield
rescue SystemStackError => e
  puts e.class
end
try { [a == b, a == c, a != b, a.eql?(b), a.eql?(c)] }
try { [[a] == [b], [c, a].include?(b)] }
try { [a.nxt == b, a.nxt.equal?(a)] }
