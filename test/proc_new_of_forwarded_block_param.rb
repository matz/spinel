# Proc.new(&b) and proc(&b) in a method inlined at its call site, where the
# caller passed a Proc with `&`: the Proc itself, and ArgumentError for none.
class Foo
  def call_it(&block)
    pr = Proc.new(&block)
    pr.call
  end
end
def give_it = proc { :ok }
p Foo.new.call_it(&give_it())
p Foo.new.call_it { :literal }

def a1(&block) = Proc.new(&block)
def a2(&block) = proc(&block)
def a3(&block)
  pr = Proc.new(&block)
  [pr.call(2), pr.lambda?]
end
x = give_it
l = lambda { |v| v * 3 }
p a1(&x).call
p a1(&x).equal?(x)
p a2(&l).lambda?
p a3(&l)
p a3 { |v| v + 1 }
p((a1 rescue $!.message))
p((a1(&nil) rescue $!.message))
n = nil
p((a2(&n) rescue $!.message))
p a1(&:upcase).call("a")
p a1(&5.method(:+)).call(1)
