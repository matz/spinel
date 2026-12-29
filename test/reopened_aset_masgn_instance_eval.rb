# A `self[k]` target in an `instance_eval` block, with a reopened Hash#[]=
# or Array#[]= and another multiple assignment that calls it: the values
# go to the block's own self.
class Hash
  def []=(k, v)
    store(k, v)
  end
end
h = {}
h[:a], h[:b] = 1, 2
h.instance_eval { self[:c], self[:d] = 3, 4 }
p h
r = h.instance_exec(9) { |z| self[:e], self[:f] = z, z + 1 }
p h, r

class Box
  def fill(h)
    h.instance_eval { self[:g], self[:h] = 7, 8 }
  end
end
Box.new.fill(h)
p h

class Array
  alias orig_set []=
  def []=(i, v)
    orig_set(i, v)
  end
end
a = [1, 2, 3, 4]
a[0], a[1] = 10, 20
a.instance_eval { self[2], self[3] = 30, 40 }
p a
