module Lib
  class Base; end
  class Options < Lib::Base
    def kind = "lib"
  end
end

module Faraday
  class Options < Struct
    def self.from(value) = value ? new(*value) : new
  end

  module Retry
    class Middleware
      class Options < Faraday::Options.new(:max, :interval)
        def total = max.to_i + interval.to_i
      end
    end
  end
end

o = Faraday::Retry::Middleware::Options.from([2, 3])
p o
puts o.total
puts Lib::Options.new.kind
