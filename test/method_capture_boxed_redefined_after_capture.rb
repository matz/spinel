class K
  def m; 1; end
  def m; 2; end
end
class L < K; end
x = [L.new, 3].first
y = x.method(:m)
class L; def m; 10; end; end
p y.call
