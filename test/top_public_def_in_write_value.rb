x = begin
  public def lead_rest(a, b, *rest) = [self, a, b, rest]
  def call(args) = 0.lead_rest(*args)
  call([1, 2, 3, 4])
end
p x

y = begin
  public def who = self
end
p y, "s".who, 5.who

z = if ARGV.empty?
  public def twice = [self, self]
  :defined
end
p z, :k.twice

s = t = begin
  public def inspect_me = "<#{self}>"
end
p s, t, 1.5.inspect_me

u = while true
  public def boxed = [self]
  break 3.boxed
end
p u
