module HTTP2
  module Header
    class Decompressor
      include BufferUtils
      def initialize(settings = Settings.new)
      end
      def integer(buf, n)
        if n.zero?
        end
      end
      def string(buf)
        str = read_str(buf, len)
      end
      def header(buf)
        case header_type
        when :indexed
          header_value = string(buf)
        end
        @cc.listen_on_table do
          until buf.empty?
            if frame
            end
          end
        end
      end
    end
  end
end
