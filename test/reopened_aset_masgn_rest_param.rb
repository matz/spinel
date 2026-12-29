# A reopened `[]=` with a rest parameter forwards to an alias of the builtin:
# a multiple-assignment index target gives the result CRuby gives.
class Array
  alias_method :old_aset, :[]=
  def []=(*args)
    old_aset(*args)
  end
end
a = [0, 0]
a[0], a[1] = 1, 2
p a

class Hash
  alias old_aset []=
  def []=(k, *rest)
    old_aset(k, *rest)
  end
end
h = {}
h[:a], h[:b] = 1, 2
p h
