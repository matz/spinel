class A; def self.k = :a; end
p A.k
A.instance_eval { def k = :patched }
p A.k
if ARGV.size > 5
  A.instance_eval { def z = 1 }
end
p A.respond_to?(:z)
