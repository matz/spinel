require_relative "hashdel"
h = Hash.new(9)
h[:a] = false
h["b"] = nil
h[3] = [4]
p HashOps.fetch(h, :a), HashOps.fetch(h, "b")
p HashOps.delete(h, :a), HashOps.delete(h, "b"), HashOps.delete(h, 3)
p HashOps.delete(h, :missing), h, h[:missing]
[:absent, "no"].each do |key|
  begin
    HashOps.fetch(h, key)
  rescue KeyError => e
    p e.message, e.key, e.receiver.equal?(h)
  end
end
ice = {x: 7}.freeze
p HashOps.delete(ice, :missing), HashOps.delete(ice, :x), ice
