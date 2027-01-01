def take(*args, **kw) = [args, kw]
def pass(...) = take(...)
def forward(*, **) = take(*, **)
def literals(*, **) = [[*], { ** }]
def ends(a, *, b) = [a, [*], b]
def named(*args, **kw) = [args, kw]

p pass, pass(1, k: 2), pass(**{})
p forward, forward(1), forward(k: 2), forward
p literals, literals(1, k: 2), ends(1, 2), ends(1, 2, 3)
p named, named.first.equal?(named.first), named.last.equal?(named.last)

class Base
  def call(*args, **kw) = [args, kw]
end
class Child < Base
  def call(*, **) = super
end
p Child.new.call, Child.new.call(1, k: 2)
