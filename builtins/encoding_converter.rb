# Encoding metadata only. Spinel does not transcode strings.
module Spinel__Econv
  ASCII_COMPAT = {
    "UTF-16BE" => "UTF-8", "UTF-16LE" => "UTF-8", "UTF-32BE" => "UTF-8", "UTF-32LE" => "UTF-8",
    "UTF-16" => "UTF-8", "UTF-32" => "UTF-8", "CESU-8" => "UTF-8", "IBM037" => "ISO-8859-1",
    "ISO-2022-JP" => "stateless-ISO-2022-JP", "CP50220" => "CP51932", "CP50221" => "CP51932",
    "ISO-2022-JP-KDDI" => "stateless-ISO-2022-JP-KDDI"
  }.freeze
  # Most encodings convert directly to UTF-8. These have an intermediate step.
  VIA = {
    "IBM037" => "ISO-8859-1",
    "ISO-2022-JP" => "stateless-ISO-2022-JP",
    "stateless-ISO-2022-JP" => "EUC-JP",
    "CP50220" => "CP51932", "CP50221" => "CP51932",
    "SJIS-DoCoMo" => "UTF8-DoCoMo", "SJIS-KDDI" => "UTF8-KDDI", "SJIS-SoftBank" => "UTF8-SoftBank",
    "ISO-2022-JP-KDDI" => "stateless-ISO-2022-JP-KDDI",
    "stateless-ISO-2022-JP-KDDI" => "UTF8-KDDI"
  }.freeze
  UNAVAILABLE = %w[Emacs-Mule EUC-TW Windows-1258 GB1988 macCentEuro macThai ISO-2022-JP-2 MacJapanese UTF-7].freeze
  MOBILE = %w[UTF8-DoCoMo UTF8-KDDI UTF8-SoftBank].freeze

  def self.name_of(value)
    return value.name if value.is_a?(Encoding)
    str = String.try_convert(value)
    unless str
      name = value.nil? ? "nil" : (value == true || value == false ? value.to_s : value.class.to_s)
      raise TypeError, "no implicit conversion of #{name} into String"
    end
    raise ArgumentError, "string contains null byte" if str.include?("\0")
    begin
      Encoding.find(str)&.name || str
    rescue ArgumentError
      str
    end
  end

  def self.route(name)
    return nil if UNAVAILABLE.include?(name)
    begin
      return nil unless Encoding.find(name)
    rescue ArgumentError
      return nil
    end
    names = [name]
    while name != "UTF-8"
      name = VIA[name] || "UTF-8"
      names << name
    end
    names
  end

  def self.path(src, dst)
    return nil if src == dst
    left = route(src)
    right = route(dst)
    return nil unless left && right
    # Stop at the first shared encoding. Japanese and mobile encodings
    # also have direct links that bypass UTF-8.
    while left.size > 1 && right.size > 1 && left[-2] == right[-2]
      left.pop
      right.pop
    end
    right.pop
    a = left[-2]
    b = right.last
    if (a == "EUC-JP" && b == "Shift_JIS") || (b == "EUC-JP" && a == "Shift_JIS") ||
       (MOBILE.include?(a) && MOBILE.include?(b))
      left.pop
    end
    left + right.reverse
  end

  DECORATORS = [
    [0x8000, "xml_text_escape", "xml_text"], [0x10000, "xml_attr_content_escape", "xml_attr_content"],
    [0x100000, "xml_attr_quote", "xml_attr_quote"], [0x1000, "crlf_newline", "crlf_newline"],
    [0x2000, "cr_newline", "cr_newline"], [0x4000, "lf_newline", "lf_newline"],
    [0x100, "universal_newline", "universal_newline"]
  ].freeze
  NEWLINES = 0x7100

  def self.int_of(v)
    return v if v.is_a?(Integer)
    unless v.respond_to?(:to_int)
      name = v == true ? "true" : v == false ? "false" : v.class.to_s
      raise TypeError, "no implicit conversion of #{name} into Integer"
    end
    n = v.to_int
    return n if n.is_a?(Integer)
    raise TypeError, "can't convert #{v.class} to Integer (#{v.class}#to_int gives #{n.class})"
  end

  # Only decorator flags affect the path.
  def self.flags_of(opts)
    flags = 0
    invalid = opts[:invalid]
    unless invalid.nil?
      raise ArgumentError, "unknown value for invalid character option" unless invalid == :replace
    end
    undef_ = opts[:undef]
    unless undef_.nil?
      raise ArgumentError, "unknown value for undefined character option" unless undef_ == :replace
    end
    xml = opts[:xml]
    unless xml.nil?
      raise ArgumentError, "unexpected value for xml option" unless xml.is_a?(Symbol)
      flags |= case xml
               when :text then 0x8000
               when :attr then 0x110000
               else raise ArgumentError, "unexpected value for xml option: #{xml}"
               end
    end
    newline = opts[:newline]
    unless newline.nil?
      raise ArgumentError, "unexpected value for newline option" unless newline.is_a?(Symbol)
      return flags | case newline
                     when :universal then 0x100
                     when :crlf then 0x1000
                     when :cr then 0x2000
                     when :lf then 0x4000
                     else raise ArgumentError, "unexpected value for newline option: #{newline}"
                     end
    end
    flags |= 0x100 if opts[:universal_newline]
    flags |= 0x1000 if opts[:crlf_newline]
    flags |= 0x2000 if opts[:cr_newline]
    flags |= 0x4000 if opts[:lf_newline]
    flags
  end

  # the flags of a call: its third argument, or its options
  def self.flags_given(flags, opts)
    return flags_of(opts) if flags.nil?
    raise ArgumentError, "wrong number of arguments (given 4, expected 2..3)" unless opts.empty?
    n = int_of(flags)
    raise RangeError, "integer #{n} too small to convert to 'int'" if n < -2147483648
    raise RangeError, "integer #{n} too big to convert to 'int'" if n > 2147483647
    n
  end

  def self.decorators(flags) = DECORATORS.select { |d| flags & d[0] != 0 }

  def self.describe(src, dst, flags)
    names = [src, dst].reject(&:empty?).join(" to ")
    marks = [DECORATORS[6], *DECORATORS[3, 3], *DECORATORS[0, 3]].select { |d| flags & d[0] != 0 }.map { |d| d[2] }.join(",")
    return names.empty? ? "no-conversion" : names if marks.empty?
    names.empty? ? marks : "#{names} with #{marks}"
  end

  def self.not_found(src, dst, flags)
    raise Encoding::ConverterNotFoundError, "code converter not found (#{describe(src, dst, flags)})"
  end

  def self.conflicting_decorators?(flags)
    newline = flags & NEWLINES
    (newline & (newline - 1)) != 0 || (flags & 0x18000) == 0x18000
  end

  # the steps of a conversion with its decorators, as convpath lists them
  def self.steps(names, flags)
    pairs = names.each_cons(2).map { |a, b| [Encoding.find(a), Encoding.find(b)] }
    marks = decorators(flags).map { |d| d[1].b }
    # Normalizing UTF8-MAC to UTF-8 also follows the decorators.
    return pairs + marks unless ASCII_COMPAT.key?(names.last) || names == ["UTF8-MAC", "UTF-8"]
    pairs[0...-1] + marks + pairs[-1..]
  end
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
    name = Spinel__Econv::ASCII_COMPAT[Spinel__Econv.name_of(encoding)]
    name && Encoding.find(name)
  end

  def self.search_convpath(source, destination, flags = nil, **opts)
    flags = Spinel__Econv.flags_given(flags, opts)
    src = Spinel__Econv.name_of(source)
    dst = Spinel__Econv.name_of(destination)
    names = Spinel__Econv.path(src, dst)
    Spinel__Econv.not_found(src, dst, flags) if names.nil? || Spinel__Econv.conflicting_decorators?(flags)
    Spinel__Econv.steps(names, flags)
  end

  def initialize(*args, **opts)
    raise NotImplementedError, "Encoding::Converter: transcoding is not supported"
  end
end
