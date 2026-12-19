module Faraday
  class Options < Struct
    def self.options(mapping)
      mapping.size
    end

    def hello
      "hi #{self[members.first]}"
    end
  end

  module Retry
    class Options < Faraday::Options.new(:max, :interval)
      def total
        max.to_i + interval.to_i
      end
    end
  end
end

o = Faraday::Retry::Options.new(2, 3)
p o
puts o.total
puts o.hello
puts Faraday::Retry::Options.options({a: 1})

class Base < Struct
  def self.opts(h) = h.size
end

class Sub < Base.new(:a) do
    def twice = a * 2
  end
end

p Sub.new(4).twice
puts Sub.opts({a: 1})
