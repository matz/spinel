class Source
  def self.to_hash
    yield
  end
end
begin
  p({}.merge(Source))
rescue LocalJumpError
  p :no_block
end
