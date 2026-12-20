def f1(a, *) = a
def f5(a, **) = a
def f6(a, *, **) = a
def f7(a, &) = a
def f8(*) = 1
def g(...) = f1(...)
[[], [1], [1, 2]].each do |args|
  p((f1(*args) rescue $!.message))
  p((f5(*args) rescue $!.message))
  p((f6(*args) rescue $!.message))
  p((f7(*args) rescue $!.message))
  p((f8(*args) rescue $!.message))
  p((g(*args) rescue $!.message))
  p((send(:f1, *args) rescue $!.message))
  p((method(:f1).call(*args) rescue $!.message))
end
p((f1 rescue $!.message))
p((f5 rescue $!.message))
p((f5(1, 2) rescue $!.message))
p((f7(1, 2) rescue $!.message))
p((g rescue $!.message))
class A; def f(a, *) = [:A, a]; end
class B; def f(a, *) = [:B, a]; end
class C; def g(a, *, **) = a; def h(a, b = 2, *) = [a, b]; end
[A.new, B.new].each do |o|
  [[], [1], [1, 2]].each do |args|
    p((o.f(*args) rescue $!.message))
    p((o.f rescue $!.message)) if args.empty?
  end
end
c = C.new
[[], [1], [1, 2, 3]].each do |args|
  p((c.g(*args) rescue $!.message))
  p((c.h(*args) rescue $!.message))
  p((c.public_send(:h, *args) rescue $!.message))
  p((c.method(:h).call(*args) rescue $!.message))
  p((c.method(:g).to_proc.call(*args) rescue $!.message))
end
p C.instance_method(:h).arity, C.instance_method(:g).arity
