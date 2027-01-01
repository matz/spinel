class Resolv
  class DNS
    class Resource
      attr_reader :ttl

      ClassValue = nil

      def ==(other) = self.class == other.class && values == other.values

      def eql?(other) = self == other

      def hash = values.hash

      protected

      def values = []

      class HINFO < Resource
        TypeValue = 13

        attr_reader :cpu, :os

        def initialize(cpu, os)
          @cpu = cpu
          @os = os
        end

        protected

        def values = [@cpu, @os]
      end

      class TXT < Resource
        TypeValue = 16

        attr_reader :strings

        def initialize(first, *rest) = @strings = [first, *rest]

        def data = @strings.join

        protected

        def values = @strings
      end

      class CAA < Resource
        TypeValue = 257

        attr_reader :flags, :tag, :value

        def initialize(flags, tag, value)
          unless flags.is_a?(Integer) && (0..255).cover?(flags)
            raise ArgumentError, "flags must be an Integer between 0 and 255"
          end
          raise ArgumentError, "length of tag must be between 1 and 15" unless (1..15).cover?(tag.bytesize)
          @flags = flags
          @tag = tag
          @value = value
        end

        def critical? = @flags & 0x80 != 0

        protected

        def values = [@flags, @tag, @value]
      end

      module IN
        ClassValue = 1

        class HINFO < Resource::HINFO
          ClassValue = 1
        end

        class TXT < Resource::TXT
          ClassValue = 1
        end

        class CAA < Resource::CAA
          ClassValue = 1
        end
      end
    end
  end
end
