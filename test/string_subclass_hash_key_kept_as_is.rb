class S < String
  def to_param = "#{self}-1"
end

h = { S.new("k") => 1 }
p h.keys[0].class
p h.keys[0].frozen?

k = S.new("j")
h2 = {}
h2[k] = 2
p h2.keys[0].class
p h2.keys[0].equal?(k)
h2.each_key { |x| p x.class }
h2.each { |x, v| puts x.to_param, v }
p h2[S.new("j")]
p h2["j"]

# a String's own key is still a frozen copy
s = +"plain"
h3 = { s => 1 }
p h3.keys[0].frozen?, h3.keys[0].equal?(s)
