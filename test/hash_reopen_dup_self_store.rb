# {}.dup through a reopened dup that stores through self.
class Hash
  def dup
    self[:dup] = true
    self
  end
end
p({}.dup)
h = {}
p h.dup
