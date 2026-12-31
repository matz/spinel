class EnsureBase
  def self.pull
    require File.expand_path("ensure_token", __dir__)
    nil
  end

  def self.stamp(n)
    define_method(n) { :base }
  end

  def self.ensure_option(n)
    attr_accessor(:value)
  ensure
    pull
  end
end
