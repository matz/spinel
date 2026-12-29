module Deep
  SEEN = crate(0).tag
  def self.tag(x) = x.tag
end
p Deep::SEEN
