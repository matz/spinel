class C
  def initialize; @i = 1; end
  def set(v); @i = v; v; end
  def f(a, b); [a, b]; end
  def nxt(step = set(6)); step; end
  def nxtk(step: set(7)); step; end
  def a3; @i = 1; f(@i, nxtk); end
  def a7; @i = 1; o = self; f(@i, o.nxt); end
  def a9; @i = 1; "#{@i}#{nxt}"; end
end
c = C.new
%i[a3 a7 a9].each { |m| p [m, c.send(m)] }
