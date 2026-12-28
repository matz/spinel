# A Symbol's to_proc reached through a send whose name is one of a few
# literals is the Proc that sends the Symbol, as `:upcase.to_proc` is
pr = :upcase.send(ARGV.size > 9 ? :x : :to_proc)
p pr.call("a")
q = :size.public_send(ARGV.empty? ? :to_proc : :to_s)
p q.call([1, 2, 3]), q.call("abcd")
p %w[x yy].map(&:to_sym.send(ARGV.size > 9 ? :x : :to_proc))
