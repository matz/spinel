class Resolv
  class DNS
    module Label
      class Str
        attr_reader :string, :downcase

        def initialize(string)
          if string.bytesize > 63
            raise ArgumentError, "DNS label is too long (#{string.bytesize} bytes, max 63): #{string.inspect}"
          end
          @string = string
          @downcase = string.b.downcase
        end

        def to_s = @string
        def inspect = "#<Resolv::DNS::Label::Str #{self}>"
        def ==(other) = other.is_a?(Str) && @downcase == other.downcase
        def eql?(other) = self == other
        def hash = @downcase.hash
      end
    end

    class Name
      def self.create(arg)
        return arg if arg.is_a?(Name)
        raise ArgumentError, "cannot interpret as DNS name: #{arg.inspect}" unless arg.is_a?(String)
        absolute = arg.end_with?(".")
        # Empty labels are skipped, so "a..b" is the name a.b.
        parts = arg.split(".").reject(&:empty?)
        begin
          name = new(parts, absolute)
        rescue ArgumentError => e
          raise ResolvError, e.message
        end
        # The wire form has a length byte per label and a final zero.
        size = 1
        parts.each do |part|
          size += part.bytesize + 1
          raise ResolvError, "DNS name is too long (#{size} octets, max 255): #{arg.inspect}" if size > 255
        end
        name
      end

      def initialize(labels, absolute = true)
        @labels = labels.map do |label|
          case label
          when String then Label::Str.new(label)
          when Label::Str then label
          else raise ArgumentError, "unexpected label: #{label.inspect}"
          end
        end
        @absolute = absolute
      end

      def absolute? = @absolute
      def length = @labels.length
      def [](index) = @labels[index]
      def to_a = @labels
      def to_s = @labels.join(".")
      def inspect = "#<Resolv::DNS::Name: #{self}#{@absolute ? "." : ""}>"
      def ==(other) = other.is_a?(Name) && @absolute == other.absolute? && @labels == other.to_a
      def eql?(other) = self == other
      def hash = @labels.hash ^ @absolute.hash

      def subdomain_of?(other)
        raise ArgumentError, "not a domain name: #{other.inspect}" unless other.is_a?(Name)
        return false if @absolute != other.absolute? || length <= other.length
        @labels[-other.length, other.length] == other.to_a
      end
    end
  end
end
