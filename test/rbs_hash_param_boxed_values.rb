# A Hash a signature declares `Hash[String, Integer]` (or String values), whose
# values inference keeps boxed because they are read out of an Array of mixed
# values: it is what the signature says, and the caller's own object. A
# parameter given one raised "wrong argument type Hash (expected Hash)".
class T8k
  # @rbs @kept: Hash[String, Integer]

  def kept = @kept
  # @rbs (Hash[String, Integer] h) -> Integer
  def self.str_int(h)
    h["zz"] = 9
    h.size
  end
  # @rbs (Hash[String, String] h) -> String
  def self.str_str(h)
    h.map { |k, v| "#{k}=#{v}" }.join(",")
  end
  # @rbs (Hash[Integer, String] h) -> String
  def self.int_str(h)
    h.map { |k, v| "#{k}=#{v}" }.join(",")
  end
  # @rbs (Hash[Symbol, Integer] h) -> String
  def self.sym_int(h)
    h.map { |k, v| "#{k}=#{v}" }.join(",")
  end
  # @rbs (Hash[String, Integer]? h) -> String
  def self.maybe(h)
    h.nil? ? "none" : h.size.to_s
  end
  # @rbs (Array[untyped] rows) -> Hash[String, Integer]
  def self.counts(rows)
    out = { "" => 0 }
    out.delete("")
    rows.each { |r| out[r[0].to_s] = r[1] }
    out
  end
  # @rbs (Hash[String, Integer] h) -> void
  def keep(h)
    @kept = h
    @kept["new"] = 5
  end
end
mixed = [["a", 3, "x"], ["b", 4, "y"]]
h = {}
mixed.each { |r| h[r[0].to_s] = r[1] }
puts T8k.str_int(h), h.size
g = {}
mixed.each { |r| g[r[0].to_s] = r[2] }
puts T8k.str_str(g)
i = {}
mixed.each { |r| i[r[1].to_i] = r[2] }
puts T8k.int_str(i)
y = {}
mixed.each { |r| y[r[0].to_s.to_sym] = r[1] }
puts T8k.sym_int(y)
puts T8k.maybe(h), T8k.maybe(nil)
t = T8k.new
t.keep(h)
puts h.size, t.kept.size, t.kept["a"]
puts T8k.str_int({ "q" => 1 })
puts T8k.counts(mixed).map { |k, v| "#{k}#{v}" }.join, T8k.str_int(T8k.counts(mixed))
