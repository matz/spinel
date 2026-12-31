class BlockBase
  def self.pull
    require File.expand_path("block_token", __dir__)
    nil
  end

  def self.stamp(n)
    define_method(n) { :base }
  end

  def self.block_option(n)
    attr_accessor(:value, &pull)
  end
end
