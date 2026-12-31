# `C.extend(M) if cond` extends the top-level M, which `extend M` inside class C, where C::M is nearer, does not name.
module M; def tag = :top; end
class C; end
module C::M; def tag = :nested; end
C.extend(M) if ARGV.empty?
p C.tag
