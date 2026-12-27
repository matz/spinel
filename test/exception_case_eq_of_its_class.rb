# === of a rescued exception whose class defines it, beside one whose class
# does not: that one is Object#===.
class My < StandardError
  def ===(o) = o == 5
end
def get(k)
  raise k, "a"
rescue => x
  x
end
r = get(RuntimeError)
m = get(My)
p r === r, r === 5, m === 5, m === m, r&.===(r), m&.===(5)
p [5, 6].map { |v| m === v }
puts "yes" if m === 5
puts "no" unless r === 5
