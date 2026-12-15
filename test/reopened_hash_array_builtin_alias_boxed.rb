# An alias of a builtin's own method in a reopened Hash or Array reaches a
# value known only at run time (a boxed receiver), through the dispatch on
# its class, as a reopened String's or Symbol's alias does.

class Hash
  alias_method :blank?, :empty?
  alias_method :has?, :key?
  alias each_kv each_pair
end

class Array
  alias_method :blank?, :empty?
  alias_method :at_index, :at
end

class String
  def blank? = strip.empty?
end

def blank_of(o) = o.blank?

[{}, { class: "x", n: 1 }, { "k" => 1 }, [], [1, 2], "", "  ", "s"].each do |v|
  p [v, blank_of(v)]
end

def has_key(o, k) = o.has?(k)
p has_key({ a: 1 }, :a)
p has_key({ a: 1, b: "x" }, :c)

def pairs(o)
  out = []
  o.each_kv { |k, v| out << "#{k}=#{v}" }
  out.join(",")
end
p pairs({ a: 1, b: "two" })
p pairs({ "x" => [1] })

def second(o) = o.at_index(1)
p second([:a, :b])
p second(["s", 2, nil])

# a typed receiver still names the builtin's method
h = { z: 0 }
p h.blank?, h.has?(:z)
a = [3, 4]
p a.blank?, a.at_index(0)
