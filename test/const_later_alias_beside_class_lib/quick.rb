module Codec
  module Quick
    class Reader
      def initialize(text, sep)
        @text = text
        @sep = sep
      end

      def read = [@text, @sep, :quick]
      def self.kind = "quick"
    end

    class Fault < StandardError
      def message = "quick fault: #{super}"
    end

    module Sizes
      def self.of(x) = -x.size
    end
  end

  begin
    send(:remove_const, :Reader)
  rescue
    # not there
  end
  Reader = ::Codec::Quick::Reader unless defined?(::Codec::Reader)
  remove_const(:Fault)
  Fault = Quick::Fault
  remove_const :Sizes
  Sizes = Quick::Sizes unless defined?(Sizes)
  # there already: never written
  Strict = Quick unless defined?(::Codec::Strict)
end
