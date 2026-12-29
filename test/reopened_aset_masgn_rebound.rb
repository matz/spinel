# A later class body binds the builtin `[]=` again with alias or alias_method:
# a multiple-assignment index target then calls the builtin store, as CRuby does.
class Array
  alias orig_set []=
  def []=(i, v)
    orig_set(i, v * 10)
  end
end
class Array
  alias []= orig_set
end
a = [0, 0]
a[0], x = 1, 2
p a

class Hash
  alias_method :orig_set, :[]=
  def []=(k, v)
    orig_set(k, v * 10)
  end
end
class Hash
  alias_method :[]=, :orig_set
end
h = {}
h[:a], h[:b] = 1, 2
p h
