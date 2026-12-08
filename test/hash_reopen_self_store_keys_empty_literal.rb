# A key store through self in a reopened Hash's method is one on the
# receiver of each call of the method: an empty {} literal reaching such a
# call takes its key kind from the store.
class Hash
  def tag
    self[:dup] = true
    self
  end
  def tag2(k) = (self[k] = 1; self)
  def mark(k)
    store(k, [k])
    self
  end
end
h = {}
p h.tag
p({}.tag2(:a))
g = {}
g.tag2(3)
p g
p({}.mark(:z))
p({}.tag2("s"))
