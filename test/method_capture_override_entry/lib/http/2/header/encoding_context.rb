module HTTP2
  module Header
    class EncodingContext
      STATIC_TABLE = [
      ].freeze
      def initialize(settings = Settings.new)
      end
      def dup
        other.instance_eval do
        end
        case type
        when :changetablesize
        end
      end
      def encode(headers, &block)
        if @_max_table_size_updated
          yield cmd
        end
      end
    end
  end
end
