# spinel: defer-refusals
# A refused call inside parentheses (`(dn = g; case ... end)`) raises where
# it stands: the arm that needs no run-time name still runs, as under
# CRuby. Before, the whole parenthesized statement was replaced by the raise.
module CM
  def s=(v); puts("s= #{v}"); end
  def gen(g)
    if respond_to?(g, true)
      (dn = g; case dn.to_s when "s=" then send(:s=, 1) else send(dn, 1) end)
    else
      puts "proxy #{g}"
    end
  end
  def tail(g)
    if respond_to?(g, true)
      (dn = g; case dn.to_s when "s=" then send(:s=, 2); :set else send(dn, 2) end)
    else
      :proxy
    end
  end
end
class Person; extend CM; end
Person.gen([:s=, :x][ARGV.size])
Person.gen(:"t#{"x"}")
p Person.tail([:s=, :x][ARGV.size])
p Person.tail(:"t#{"x"}")
# a tail case whose subject writes temps ahead of its statement
def fmt(n, code)
  case sprintf("%d", n)
  when "1" then 10
  when "2" then send(code, 2); 20
  else 30
  end
end
p fmt([1, 2][ARGV.size], "3"), fmt(3, "3")
