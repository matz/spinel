class K; def to_s = "k"; end
public def pm(a) = [:pm, self.class, a]
def m(a) = [:m, self.class, a]
def ps(n) = self.public_send(n, 1)
def pr(n) = public_send(n, 2)
def sd(n) = send(n, 3)
def ssd(n) = self.__send__(n, 4)
def two(n) = [self.public_send(n, 5), public_send(n, 6)]
def nest(n) = ps(n)
def nest2(n) = self.public_send(:ps, n)
[self, "s", K.new, 7].each do |r|
  p((r.send(:ps, :pm) rescue $!.message))
  p((r.send(:ps, :m) rescue $!.message))
  p((r.send(:pr, :pm) rescue $!.message))
  p((r.send(:pr, :m) rescue $!.message))
  p((r.send(:sd, :m) rescue $!.message))
  p((r.send(:ssd, :pm) rescue $!.message))
  p((r.send(:two, :pm) rescue $!.message))
  p((r.send(:nest, :pm) rescue $!.message))
  p((r.send(:nest2, :pm) rescue $!.message))
end
p ps(:pm), pr(:pm), (ps(:m) rescue $!.message), two(:pm), nest(:pm), (nest2(:pm) rescue $!.message)
