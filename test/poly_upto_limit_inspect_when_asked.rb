# The Enumerator of a limit that is no number asks the limit's #inspect only
# when the Enumerator is inspected.
class K
  def upto(a) = "K #{a}"
end
class String
  def inspect
    puts "inspected"
    "a String"
  end
end

n = [1, K.new][ARGV.size]
e = n.upto("c")
puts "made"
p e
