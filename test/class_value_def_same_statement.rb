# A class body in a value under a condition defines a class method a later
# call of the same statement reaches once the condition held; a call ahead
# of the body in its statement runs before it, unless the statement runs
# again (a loop's, a block's), when the body's last run has defined it.
class K; end
o = K.new
p((class Q; def self.z = :q; self; end if ARGV.empty?)&.z)
p(ARGV.empty? && (class Q2; def self.z = :q2; self; end).z)
p((K.z rescue :none), (class K; def self.z = :late; end if ARGV.empty?))
p((K.u rescue :nu), ((class K; def self.u = :u; self; end if ARGV.empty?)&.u), (K.u rescue :nu))
p((class K; def m = :m; self; end if ARGV.empty?)&.new&.m, (o.m rescue :nm))
p(ARGV.size < 5 && (ARGV.empty? ? (class K; def self.n2 = :n2; self; end) : nil)&.n2)
x = [1, 2].map { |i| [(K.v rescue :nv), (class K; def self.v = :v; end if i == 1)] }
p x
i = 0
(p((K.r rescue :nr)); (class K; def self.r = :r; end if ARGV.empty?); i += 1) while i < 2
p((def top1 = :t1 if ARGV.empty?), (top1 rescue :nt))
p((class K; def self.l = :l; end if ARGV.empty?), -> { K.l rescue :nl }.call)
