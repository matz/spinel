class BlockMid < BlockBase
  block_option :name

  def self.stamp(n)
    define_method(n) { :mid }
  end
end
