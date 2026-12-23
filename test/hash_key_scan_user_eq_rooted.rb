# spinel: gc-stress
# Hash#key and all?(pattern) over a Hash read out of a mixed Array, whose
# values' == allocates: the pairs the scan walks stay live while it runs.
class Ice
  attr_reader :n
  def initialize(n) = @n = n
  def ==(o)
    puts ("emi".dup; "eq #{n}")
    (Object.new; o) == :ice
  end
end
arr = [("emi".dup; Ice.new(("emi".dup; 1))), :x]
b = [(Object.new; arr), ("emi".dup; 1)]
p ("emi".dup; ("emi".dup; ("emi".dup; b)[("emi".dup; 0)]).include?(:ice)), ("emi".dup; (Object.new; ("emi".dup; b)[(Object.new; 0)]).index(:ice)), (Object.new; ("emi".dup; (Object.new; b)[("emi".dup; 0)]).count(:ice))
("emi".dup; (Object.new; b)[("emi".dup; 0)]).delete(:ice)
p (Object.new; (Object.new; arr).size)
h = { a: (Object.new; Ice.new(("emi".dup; 2))) }
c = [("emi".dup; h), (Object.new; 1)]
p ("emi".dup; ("emi".dup; (Object.new; c)[(Object.new; 0)]).value?(:ice)), ("emi".dup; ("emi".dup; (Object.new; c)[(Object.new; 0)]).key(:ice))
p c[0].all?([:a, :ice])
class Ice; def ===(o) = (Object.new; true); end
