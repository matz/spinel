# `C.extend(M, N) if cond` where N brings an extend of its own: of two calls, the second would be N's.
module M; def marker = :mixed_in; end
module N; define_method(:extend) { |*| puts "N#extend" }; end
class C; end
C.extend(M, N) if ARGV.empty?
p C.respond_to?(:marker)
