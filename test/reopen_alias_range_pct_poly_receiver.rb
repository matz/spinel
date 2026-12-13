class Range; alias pct_b %; def %(o) = pct_b(o); end
r = [1..3, 4..9, 7]
r.each { |q| p((q % 2).to_a) if q.is_a?(Range) }
p r.map { |q| q.is_a?(Range) ? (q % 3).to_a : q }
