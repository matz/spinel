# ...with calls on self, sends, a union of receivers and words a loop runs
class A
  def w = yield(1)
  def go(o) = [w { |x| x + 1 }, self.w { |x| x + 2 }, (o.w { |x| x + 3 } rescue $!.message)]
end
class S
  def w = yield(:s)
end
a = A.new
p a.go(A.new), a.go(S.new)
[a, S.new].each { |o| p((o.w { |x| [x] } rescue $!.message)) }
p a.send(:w) { |x| x }, (a.public_send(:w) { |x| x } rescue $!.message)
if ARGV.empty?
  class A
    private :w
  end
end
p a.go(A.new), a.go(S.new)
[a, S.new].each { |o| p((o.w { |x| [x] } rescue $!.message)) }
p a.send(:w) { |x| x }, (a.public_send(:w) { |x| x } rescue $!.message)
def esc(o)
  o.w { |x| return x }
  0
rescue NoMethodError
  :no
end
p esc(a), esc(S.new)
i = 0
while i < 3
  p((a.w { |x| x } rescue :priv))
  A.send(:public, :w) if i == 0
  A.class_eval { private :w } if i == 1
  i += 1
end
