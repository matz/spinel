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
begin
  p chain.force
rescue NameError => e
  p e.name
end
