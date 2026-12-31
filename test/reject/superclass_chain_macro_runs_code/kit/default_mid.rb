class DefaultMid < DefaultBase
  default_option :name

  def self.stamp(n)
    define_method(n) { :mid }
  end
end
