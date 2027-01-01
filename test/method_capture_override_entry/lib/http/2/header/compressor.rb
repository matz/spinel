module HTTP2
  module Header
    class Compressor
      def initialize(settings = Settings.new)
        @cc = EncodingContext.new(settings)
      end
      def string(str, buffer = "".b)
        case @cc.settings.huffman
        when :always
          if huffman.bytesize < str.bytesize
          end
        end
        case type
        when :changetablesize
          if name.is_a? Integer
          end
        end
      end
      def encode(headers)
        buffer = "".b
        headers.partition { |f, _| f.start_with? ":" }.each do |hs|
          @cc.encode(hs) do |cmd|
            header(cmd, buffer)
          end
        end
        buffer
      end
    end
  end
end
