# A yielded block keeps the name of its enclosing method even when
# that method and its yielder are both spliced at their call sites.
def nested
  p __callee__
  yield
end
alias inner nested

def outer(&b)
  p __callee__
  inner { p __callee__ }
  b.call
end
alias top outer

top { p __callee__ }
