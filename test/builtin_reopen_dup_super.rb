# A reopened Array's, Hash's or String's dup or clone calls super: CRuby's is
# Kernel's, which copies the value as the builtin's own does.
$copies = 0

class Array
  def dup
    $copies += 1
    r = super
    r << r.size
    r
  end
end

class Hash
  def clone
    $copies += 1
    c = super
    c["cloned"] = "yes"
    c
  end
end

class String
  def dup
    super + "!"
  end
end

a = [1, 2]
b = a.dup
p a, b
p b.equal?(a)

h = { "k" => "v" }
g = h.clone
p h, g

s = "ab"
p s.dup, s
p $copies
