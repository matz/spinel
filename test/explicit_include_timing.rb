module G
  def greet = "hi"
end
class K; end
p K.new.respond_to?(:greet)
K.include(G)
p K.new.respond_to?(:greet)
