class Source
  def self.to_hash
    {a: block_given? ? yield : 2}
  end
end
h = {a: 1}; p h.update(Source); p h.merge(Source) { |k, a, b| a + b }
