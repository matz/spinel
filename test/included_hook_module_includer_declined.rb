module M
  def self.included(b)
    puts "inc #{b}"
    b.extend(CM)
  end
  module CM; def hi = "hi #{name}"; end
end
class A; include M; end
module W; include M; end
puts A.hi
