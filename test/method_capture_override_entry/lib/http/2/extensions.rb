module HTTP2
  module BufferUtils
    if RUBY_VERSION > "3.4.0"
      def append_str(str, data)
      end
      def read_str(str, n)
        if enc != Encoding::BINARY
          str = str.dup if str.frozen?
        end
      end
    end
  end
  module PackingExtensions
    if RUBY_VERSION < "3.3.0"
      def pack(array_to_pack, template, buffer:, offset: -1)
        case offset
        when -1
        end
      end
    end
  end
end
