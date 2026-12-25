# A send by a name the run gives reaches an extended module's method until a
# singleton def of the name replaces it, as a send of the literal name does.
module M; def v = 1; end
class C; extend M; end
2.times do
  puts C.__send__([:v, :itself][ARGV.size])
  def C.v = 2
end
module N; def w = :mod; end
class D; extend N; end
k = [D, 1][ARGV.size]
p k.public_send([:w, :to_s][ARGV.size])
def D.w = :own
p k.public_send([:w, :to_s][ARGV.size])
