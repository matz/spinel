# Encoding metadata only. Spinel does not transcode strings.
module Spinel__Econv
  ASCII_COMPAT = {
    "UTF-16BE" => "UTF-8", "UTF-16LE" => "UTF-8", "UTF-32BE" => "UTF-8", "UTF-32LE" => "UTF-8",
    "UTF-16" => "UTF-8", "UTF-32" => "UTF-8", "CESU-8" => "UTF-8", "IBM037" => "ISO-8859-1",
    "ISO-2022-JP" => "stateless-ISO-2022-JP", "CP50220" => "CP51932", "CP50221" => "CP51932",
    "ISO-2022-JP-KDDI" => "stateless-ISO-2022-JP-KDDI"
  }.freeze
end

class Encoding::Converter
  INVALID_MASK = 0x0f
  INVALID_REPLACE = 0x02
  UNDEF_MASK = 0xf0
  UNDEF_REPLACE = 0x20
  UNDEF_HEX_CHARREF = 0x30
  PARTIAL_INPUT = 0x20000
  AFTER_OUTPUT = 0x40000
  UNIVERSAL_NEWLINE_DECORATOR = 0x100
  LF_NEWLINE_DECORATOR = 0x4000
  CRLF_NEWLINE_DECORATOR = 0x1000
  CR_NEWLINE_DECORATOR = 0x2000
  XML_TEXT_DECORATOR = 0x8000
  XML_ATTR_CONTENT_DECORATOR = 0x10000
  XML_ATTR_QUOTE_DECORATOR = 0x100000

  def self.asciicompat_encoding(encoding)
    encoding = String.try_convert(encoding) || encoding unless encoding.is_a?(Encoding)
    if encoding.is_a?(String) && encoding.include?("\0")
      raise ArgumentError, "string contains null byte"
    end
    enc = begin
      Encoding.find(encoding)
    rescue ArgumentError
      nil
    end
    name = Spinel__Econv::ASCII_COMPAT[enc&.name]
    name && Encoding.find(name)
  end

  def initialize(*args, **opts)
    raise NotImplementedError, "Encoding::Converter: transcoding is not supported"
  end
end
