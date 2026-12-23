class Source
  def self.to_hash = {a: 2}
end
h = {a: 1}
f = proc { |k, old, incoming| old + incoming }
p h.merge!(Source, &f)
