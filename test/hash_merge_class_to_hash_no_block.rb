class Source
  def self.to_hash
    {a: block_given? ? yield : 2}
  end
end
p({a: 1}.merge(Source))
