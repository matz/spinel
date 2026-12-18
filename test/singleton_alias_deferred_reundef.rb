S = Struct.new(:x)
class << S
  undef_method :[]
end

chain = [1].lazy.map do |x|
  class << S
    alias saved []
  end
  :completed
end

def S.[](x) = x + 10
p chain.force
class << S
  undef_method :[]
end
begin
  p chain.force
rescue NameError => e
  p e.name
end
def S.[](x) = x + 20
p chain.force
