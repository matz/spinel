def collect(*args, **kw) = [args, kw]
def forward(...) = collect(...)
def separate(*, **) = [collect(*, **), [*], {**}]
def middle(first, *, last) = [first, [*], last]
def named(*args, **kw) = [args << 1, kw.merge!(a: 2)]

p forward, forward(1, x: 2), forward
p separate, separate(1, x: 2), separate
p middle(1, 2), middle(1, 2, 3)
p named, named

class Parent
  def call(*args, **kw) = [args, kw]
end
class Child < Parent
  def call(*, **) = super
end
p Child.new.call, Child.new.call(1, x: 2)
