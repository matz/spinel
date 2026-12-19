module Faraday
  class Options < Struct
    def self.options(m) = m.size
  end
  module Retry
    class Options < Faraday::Options.new(:max, :interval)
    end
    DEFAULT = Options.new(:x, :y)
  end
end
p Faraday::Retry::DEFAULT.to_a
p Faraday::Retry::DEFAULT.class
