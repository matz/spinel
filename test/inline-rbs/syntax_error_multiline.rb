# A malformed continued signature is ignored as a whole, with one warning
# at its first line.
class Greeter
  #: (Integer,
  #   String) -> -> String
  def greet(n, s)
    s * n
  end
end

puts Greeter.new.greet(2, "a")
