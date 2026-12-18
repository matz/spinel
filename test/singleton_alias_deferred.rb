S = Struct.new(:x)
class << S
  undef_method :[]
end

chain = [1].lazy.map do |x|
  class << S
    alias saved []
  end
  S.saved(x)
end

def S.[](x) = x + 10
p chain.force
