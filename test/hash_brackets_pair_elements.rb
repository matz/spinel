# Hash[array] takes each element as a [key, value] pair or a one-element
# [key] (its value nil); a non-array element or one of any other length is
# CRuby's ArgumentError.
def t
  r = yield
  puts "ok #{r.inspect}"
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
end

t { Hash[[:a]] }
t { Hash[[nil]] }
t { Hash[[[:a, :b, :c]]] }
t { Hash[[[:a, 1], [:b], 42, [:d, 2], [:e, 2, 3], []]] }
t { Hash[[[:a, 1], [:b]]] }
t { Hash[[[1, 2], []]] }
t { Hash[[]] }
t { Hash[[["k", "v"], ["j"]]] }
a = [[1, 2], [3]]
t { Hash[a] }
b = [[1, 2], 5]
t { Hash[b] }
t { Hash[[[1, 2], [3, 4]]] }
