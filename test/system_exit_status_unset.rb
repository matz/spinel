# SystemExit#status of a subclass whose initialize never calls super is nil,
# as CRuby's is: no status was stored. It answered 0.
class E < SystemExit
  def initialize; end
end
class F < SystemExit
  def initialize(n); super(n + 1); end
end
class G < SystemExit; end
e = E.new
p e.status
p e.success?
begin
  raise E
rescue SystemExit => x
  p x.status
  p x.success?
end
p F.new(2).status, G.new.status, G.new(false).status, SystemExit.new.status, SystemExit.new(true, "m").status
begin
  exit 3
rescue SystemExit => x
  p x.status + 1
end
begin
  exit
rescue => y
  p :no
rescue Exception => y
  p y.status, y.success?
end
def st(x) = x.status
p st(E.new), st(F.new(1))
v = [E.new, F.new(4), 1]
p v[0].status, v[1].status
x = F.new(6).status
p x * 2
at_exit { p $!.status }
raise E
