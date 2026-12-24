module N; def n = :n; end
module M
  include N if ARGV.empty?
  def m = (n rescue :nonn)
end
class K; include M; end
p K.new.m
