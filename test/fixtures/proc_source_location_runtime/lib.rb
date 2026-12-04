module H2
  F = __FILE__
  def self.mk = proc { }
  def self.lm = lambda { }
  def self.at(&block) = block.source_location
  def self.blk = at { }
end
