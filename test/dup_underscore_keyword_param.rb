# A keyword parameter named like an earlier _-parameter (def m(_, _: nil)):
# the keyword keeps its name and the C builds.
def handler(_, _: nil)
  :handled
end
p handler(1)
p handler(2, _: 3)
def h2(_a, *_a, _a: 1, **kw) = [kw]
p h2(1, 2, _a: 5, b: 6)
p(->(_, _: 0) { :l }.call(1, _: 2))
