# A Time package guard `unless method_defined?(:xmlschema)` was refused beside a send with a run-time name
# and the yaml package; CRuby 4.0.10 defines Time#xmlschema and #iso8601 itself.
module ActiveSupport
  class Duration
    class Scalar < Numeric
      def calc(op, other)
        Scalar.new(value.public_send(op, other)) if Scalar === other
      end
    end

    PARTS_IN_SECONDS = {
    }.freeze

    class << self
      def parts_empty?
        @parts.nil? || @parts.empty?
      end
    end
  end
end
require "time"
require "yaml"

t = Time.new(2001, 2, 3, 4, 5, 6, "+09:00")
u = Time.at(0).utc
p t.xmlschema, t.iso8601(3)
p u.xmlschema, u.iso8601(2)
p ActiveSupport::Duration.parts_empty?
p Time.method_defined?(:xmlschema), Time.method_defined?(:iso8601)
