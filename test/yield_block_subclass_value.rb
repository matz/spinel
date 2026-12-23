class Sub < Hash
  def tag = :sub
end

#: (Hash[Symbol, Integer]) -> String
def take(h) = "#{h.class} #{h.respond_to?(:tag)} #{h[:a].inspect}"

def via = yield

puts take(via { Sub[a: 16] })

x = via { Sub[a: 17] }
puts x.class
puts x.tag
puts via { Sub.new }.class
puts via { Sub[a: 18] }[:a]
