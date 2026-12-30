# ...of top-level methods, of Object's, and of a class whose methods turn a method private
def top(a) = yield(a)
def tb(a, &b) = b.call(a)
def t = (yield rescue "#{$!.class} #{$!.message}")
class P
  def zed = yield(1)
end
def go
  p t { top(1) { |x| x + 1 } }
  p t { P.new.top(1) { |x| x + 1 } }
  p t { P.new.tb(1) { |x| x + 1 } }
  p t { 3.top(1) { |x| x + 1 } }
  p t { P.new.zed { |x| x } }
end
go
public
def top(a) = yield(a * 10)
go
class Object
  public :tb
  private
  def zed2 = yield(5)
end
go
class P
  def self.shut = private(:zed)
  def self.open = public(:zed)
end
P.shut
go
P.open
go
class Q
  class << self
    def run(a) = yield(a)
    def close = private_class_method(:run)
  end
end
def rq(k) = p(t { k.run(2) { |x| x * 3 } }, t { Q.run(2) { |x| x * 4 } })
rq(Q)
Q.close
rq(Q)
