# Definite-length, universal decoding. libcrypto owns parsing, encoding and
# OID interpretation; Ruby decodes four node types. OctetString,
# UTF8String and explicit context-specific ASN1Data encode but are not decoded.
module OpenSSL
  module Native
    native_lib "openssl"
    native_obj "packages/openssl/sp_openssl.o"
    native_func :asn1_der, [:int, :string, :int], :cbinstr, "sp_openssl_asn1_der"
    native_func :asn1_integer, [:any], :cbinstr, "sp_openssl_asn1_integer"
    native_func :asn1_name, [:string, :int], :cbinstr, "sp_openssl_asn1_name"
    native_func :asn1_decode_info, [:string, :int, :int, :int], :int, "sp_openssl_asn1_decode_info"
    native_func :asn1_decode_integer, [:string], :any, "sp_openssl_asn1_decode_integer"
    native_func :asn1_decode_value, [:string, :int], :cbinstr, "sp_openssl_asn1_decode_value"
    native_func :asn1_traverse, [:string], :cbinstr, "sp_openssl_asn1_traverse"
  end

  module ASN1
    class ASN1Error < OpenSSLError; end

    # The universal tag numbers, CRuby's constants: X509::Name takes a
    # string type as one of these.
    EOC = 0
    BOOLEAN = 1
    INTEGER = 2
    BIT_STRING = 3
    OCTET_STRING = 4
    NULL = 5
    OBJECT = 6
    OBJECT_DESCRIPTOR = 7
    EXTERNAL = 8
    REAL = 9
    ENUMERATED = 10
    EMBEDDED_PDV = 11
    UTF8STRING = 12
    RELATIVE_OID = 13
    SEQUENCE = 16
    SET = 17
    NUMERICSTRING = 18
    PRINTABLESTRING = 19
    T61STRING = 20
    VIDEOTEXSTRING = 21
    IA5STRING = 22
    UTCTIME = 23
    GENERALIZEDTIME = 24
    GRAPHICSTRING = 25
    ISO64STRING = 26
    GENERALSTRING = 27
    UNIVERSALSTRING = 28
    CHARACTER_STRING = 29
    BMPSTRING = 30

    def self.decode(der)
      der = der.__send__(:to_der) if der.respond_to?(:to_der)
      der = String.new(OpenSSL.send(:comparison_string, der))
      node = decode_node(der, 0, der.bytesize, 0)
      Native.asn1_decode_info(der, 0, der.bytesize, 3)
      node
    end

    TRAVERSE_CLASSES = [:UNIVERSAL, :APPLICATION, :CONTEXT_SPECIFIC, :PRIVATE].freeze
    private_constant :TRAVERSE_CLASSES

    # Each header of the encoding, in order, as CRuby yields it: one Array of
    # depth, offset, header length, length, constructed, tag class and tag. A
    # header the decoder stops at is yielded before the error is raised.
    def self.traverse(der)
      der = der.__send__(:to_der) if der.respond_to?(:to_der)
      blob = Native.asn1_traverse(String.new(OpenSSL.send(:comparison_string, der)))
      count = blob.byteslice(0, 4).unpack1("N")
      at = 4
      count.times do
        depth, offset, header, length = blob.byteslice(at, 16).unpack("N4")
        tag = blob.byteslice(at + 18, 4).unpack1("N")
        yield [depth, offset, header, length, blob.getbyte(at + 16) == 1, TRAVERSE_CLASSES[blob.getbyte(at + 17)], tag]
        at += 22
      end
      raise ASN1Error, blob.byteslice(at + 1, blob.bytesize - at - 1) if blob.getbyte(at) == 1
      nil
    end

    def self.decode_node(der, offset, limit, depth)
      raise NotImplementedError, "ASN.1 nesting beyond 1000 levels is unavailable" if depth > 1000
      tag = Native.asn1_decode_info(der, offset, limit, 0)
      first = Native.asn1_decode_info(der, offset, limit, 1)
      last = Native.asn1_decode_info(der, offset, limit, 2)
      if tag == 16
        children = []
        while first < last
          children << decode_node(der, first, last, depth + 1)
          first = Native.asn1_decode_info(der, first, last, 2)
        end
        # CRuby's decoder also bypasses Ruby-level initializers. Each node is
        # filled through a local of its own class: one local holding all four
        # made every instance_variable_set a dispatch over the program's classes.
        sequence = Sequence.allocate
        sequence.instance_variable_set(:@value, children)
        sequence.instance_variable_set(:@tag, tag)
        sequence.instance_variable_set(:@tag_class, :UNIVERSAL)
        return sequence
      elsif tag == 2
        bytes = der.byteslice(offset, last - offset)
        number = BN.allocate
        number.instance_variable_set(:@value, Native.asn1_decode_integer(bytes))
        integer = Integer.allocate
        integer.instance_variable_set(:@value, number)
        integer.instance_variable_set(:@tag, tag)
        integer.instance_variable_set(:@tag_class, :UNIVERSAL)
        return integer
      elsif tag == 6
        bytes = der.byteslice(offset, last - offset)
        value = Native.asn1_decode_value(bytes, tag)
        name = value.byteslice(1, value.bytesize - 1)
        name.force_encoding(Encoding::US_ASCII) if value.getbyte(0) == 0
        oid = ObjectId.allocate
        oid.instance_variable_set(:@value, name)
        oid.instance_variable_set(:@tag, tag)
        oid.instance_variable_set(:@tag_class, :UNIVERSAL)
        return oid
      end
      bytes = der.byteslice(offset, last - offset)
      value = Native.asn1_decode_value(bytes, tag)
      bits = BitString.allocate
      bits.instance_variable_set(:@value, value.byteslice(1, value.bytesize - 1))
      bits.instance_variable_set(:@unused_bits, value.getbyte(0))
      bits.instance_variable_set(:@tag, tag)
      bits.instance_variable_set(:@tag_class, :UNIVERSAL)
      bits
    end
    private_class_method :decode_node

    class ASN1Data
      attr_reader :value, :tag, :tag_class
      def initialize(value, tag, tag_class)
        raise ASN1Error, "invalid tag class" unless tag_class.is_a?(Symbol)
        @value, @tag, @tag_class = value, tag, tag_class
        self
      end

      # An explicitly tagged node, as CRuby encodes ASN1Data.new([nodes],
      # tag, :CONTEXT_SPECIFIC): a constructed [tag] around the children's
      # DER. Low tag numbers only; other classes and implicit tagging are
      # not offered.
      def to_der
        raise NotImplementedError, "ASN.1 #{@tag_class} tagging is unavailable" unless @tag_class == :CONTEXT_SPECIFIC
        raise ASN1Error, "invalid tag" unless @tag.is_a?(::Integer) && @tag >= 0 && @tag < 31
        raise NotImplementedError, "implicit ASN.1 tagging is unavailable" unless @value.is_a?(Array)
        data = "".b
        @value.each do |child|
          child = child.to_der if child.respond_to?(:to_der)
          data << OpenSSL.send(:comparison_string, child)
        end
        Native.asn1_der(0xa0 | @tag, data, 0)
      end
    end
    class Primitive < ASN1Data; end
    class Constructive < ASN1Data
      include Enumerable

      def each
        if block_given?
          @value.__send__(:each) { |*nodes| yield(*nodes) }
        else
          @value.__send__(:each)
        end
        self
      end
    end

    class Sequence < Constructive
      def initialize(value, *tagging)
        raise NoMethodError, "ASN.1 tagging is unavailable" unless tagging.empty?
        super(value, 16, :UNIVERSAL)
      end
      def to_der
        raise ASN1Error, "invalid tag" if @tag.nil?
        values = @value
        values = values.__send__(:to_a) if !values.is_a?(Array) && values.respond_to?(:to_a, true)
        raise TypeError, "expected Array" unless values.is_a?(Array)
        data = "".b
        values.each do |child|
          child = child.to_der if child.respond_to?(:to_der)
          data << OpenSSL.send(:comparison_string, child)
        end
        Native.asn1_der(16, data, 0)
      end
    end

    class ObjectId < Primitive
      def initialize(value, *tagging)
        raise NoMethodError, "ASN.1 tagging is unavailable" unless tagging.empty?
        super(value, 6, :UNIVERSAL)
      end
      def to_der
        Native.asn1_der(6, OpenSSL.send(:comparison_string, @value), 0)
      end
      def oid
        Native.asn1_name(OpenSSL.send(:comparison_string, @value), 0).force_encoding(Encoding::US_ASCII)
      end
      def sn
        name = Native.asn1_name(OpenSSL.send(:comparison_string, @value), 1)
        name.empty? ? nil : name
      end
      def ln
        name = Native.asn1_name(OpenSSL.send(:comparison_string, @value), 2)
        name.empty? ? nil : name
      end
      # Object identity would silently disagree with CRuby's OID equality.
      def ==(other)
        raise NoMethodError, "OpenSSL::ASN1::ObjectId#== is unavailable"
      end
    end

    class BitString < Primitive
      attr_accessor :unused_bits
      def initialize(value, *tagging)
        raise NoMethodError, "ASN.1 tagging is unavailable" unless tagging.empty?
        super(value, 3, :UNIVERSAL)
        @unused_bits = 0
        self
      end
      def to_der
        bits = Native.int_arg(@unused_bits)
        if bits.nil?
          input = @unused_bits
          raise TypeError, "no implicit conversion into Integer" unless input.respond_to?(:to_int, true)
          converted = input.__send__(:to_int)
          raise TypeError, "no implicit conversion into Integer" unless converted.is_a?(::Integer)
          bits = Native.int_arg(converted)
        end
        raise ASN1Error, "unused_bits for a bitstring value must be in the range 0 to 7" if bits < 0 || bits > 7
        Native.asn1_der(3, OpenSSL.send(:comparison_string, @value), bits)
      end
    end

    class OctetString < Primitive
      def initialize(value, *tagging)
        raise NoMethodError, "ASN.1 tagging is unavailable" unless tagging.empty?
        super(value, 4, :UNIVERSAL)
      end
      def to_der
        Native.asn1_der(4, OpenSSL.send(:comparison_string, @value), 0)
      end
    end

    class UTF8String < Primitive
      def initialize(value, *tagging)
        raise NoMethodError, "ASN.1 tagging is unavailable" unless tagging.empty?
        super(value, 12, :UNIVERSAL)
      end
      def to_der
        Native.asn1_der(12, OpenSSL.send(:comparison_string, @value), 0)
      end
    end

    class Integer < Primitive
      def initialize(value, *tagging)
        raise NoMethodError, "ASN.1 tagging is unavailable" unless tagging.empty?
        super(value, 2, :UNIVERSAL)
      end
      def to_der
        number = @value
        number = number.instance_variable_get(:@value) || 0 if number.is_a?(BN)
        raise TypeError, "Cannot convert into OpenSSL::BN" unless number.is_a?(::Integer)
        Native.asn1_integer(number)
      end
    end

    # CRuby's constructor methods, each named after its class:
    # OpenSSL::ASN1::Sequence([...]) is OpenSSL::ASN1::Sequence.new([...]).
    def self.Sequence(value, *tagging) = Sequence.new(value, *tagging)
    def self.ObjectId(value, *tagging) = ObjectId.new(value, *tagging)
    def self.BitString(value, *tagging) = BitString.new(value, *tagging)
    def self.Integer(value, *tagging) = Integer.new(value, *tagging)
    def self.OctetString(value, *tagging) = OctetString.new(value, *tagging)
    def self.UTF8String(value, *tagging) = UTF8String.new(value, *tagging)
  end
end
