class KeywordBase
  def self.pull
    require File.expand_path("keyword_token", __dir__)
    nil
  end

  def self.stamp(n)
    define_method(n) { :base }
  end

  def self.keyword_option(n, as: pull)
    attr_accessor(:value)
  end
end
