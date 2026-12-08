early = {a: 1}
early[:b] = 2
p early
ea = [1]
ea[0] = 2
p ea

class Hash
  alias_method :plain_set, :[]=
  def []=(k, v)
    plain_set(k, v.is_a?(Integer) ? v * 10 : v)
    :ignored
  end
end

h = {a: 1}
h[:b] = 2
p h
x = (h[:c] = 3)
p x, h
h[:a] += 1
h[:d] ||= 4
h[:d] ||= 5
p h
h.store(:e, 6)
y = h.store(:f, 7)
p y, h

C = {k: 1}
OLD = C
w = (C[:k] = (C = {k: 2}; 3))
p w, OLD, C

s = {"k" => 1.5}
s["m"] = 2
s["n"] = 2.5
p s
p s.store("o", 3)
p s

class Array
  alias_method :plain_aset, :[]=
  def []=(i, v)
    plain_aset(i, v + 100)
    :ignored
  end
end

a = [1, 2, 3]
a[0] = 7
z = (a[2] = 9)
p z, a
a[1] += 1
a[5] ||= 4
p a
