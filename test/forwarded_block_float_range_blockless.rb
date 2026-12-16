# A method that hands its own block to a Float or String Range's minmax,
# min or max, called with no block anywhere: the Range's blockless form
# answers (its ends), as CRuby's does.
def f(o, &b) = o.minmax(&b)
def g(o, &b) = o.max(&b)
def h(s, &b) = s.min(&b)
p f(1.5..2.5)
p method(:f).call(0.5..4.0)
p send(:f, 1.5..2.5)
p g(1.5..3.25)
p h("b".."e")
p method(:h).call("a".."c")
