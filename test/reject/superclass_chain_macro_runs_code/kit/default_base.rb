class DefaultBase
  def self.pull
    require File.expand_path("default_token", __dir__)
    nil
  end

  def self.stamp(n)
    define_method(n) { :base }
  end

  def self.default_option(n, v = pull)
    attr_accessor(:value)
  end
end
