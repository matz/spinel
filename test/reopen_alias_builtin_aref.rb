class Hash
  alias_method :plain_get, :[]
  alias raw_get []
  def [](k)
    v = plain_get(k)
    v.nil? ? raw_get(:fallback) : v
  end
end
h = {a: 1, fallback: :fb}
p h[:a], h[:z]
s = {"k" => "v", fallback: "f"}
p s["k"], s["q"]
n = {1 => 2.5, fallback: 0.0}
p n[1], n[3]

class Array
  alias_method :plain_at, :[]
  def [](i)
    plain_at(i) || :none
  end
end
a = [1, nil, 3]
p a[0], a[1], a[9]
