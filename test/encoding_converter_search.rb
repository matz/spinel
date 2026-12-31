C = Encoding::Converter
p C.search_convpath("binary", Encoding::UTF_8)
p C.search_convpath("UTF-16LE", "ISO-8859-1")
p C.search_convpath("ISO-2022-JP", "Shift_JIS").map { |a, b| [a.name, b.name] }
p C.search_convpath("CP50220", "CP50221").map { |a, b| [a.name, b.name] }
p C.search_convpath("SJIS-KDDI", "SJIS-SoftBank")
p C.search_convpath("IBM037", "UTF-8").map { |a, b| [a.name, b.name] }
p C.search_convpath("UTF-8", "UTF-16BE", xml: :attr, newline: :crlf)
p C.search_convpath("EUC-JP", "UTF-8", C::UNIVERSAL_NEWLINE_DECORATOR)
p C.search_convpath("UTF8-MAC", "UTF-8", newline: :lf)
p C.search_convpath("UTF-8", "EUC-JP", cr_newline: true)

class SourceName
  def to_str = "us-ascii"
end
p C.search_convpath(SourceName.new, "utf-8")
def report
  p yield
rescue StandardError => e
  p e.class, e.message
end
report { C.search_convpath("utf-8", "UTF-8") }
report { C.search_convpath("utf-8", "unknown") }
report { C.search_convpath("", "") }
report { C.search_convpath("UTF-7", "UTF-8") }
report { C.search_convpath(:utf8, "UTF-8") }
report { C.search_convpath("UTF-8", "ascii\0") }
report { C.search_convpath("UTF-8", "ASCII", newline: :bad) }
report { C.search_convpath("UTF-8", "ASCII", crlf_newline: true, cr_newline: true) }
report { C.search_convpath("UTF-8", "ASCII", invalid: :bad) }
report { C.search_convpath("UTF-8", "ASCII", undef: :bad) }
report { C.search_convpath("UTF-8", "ASCII", xml: :bad) }
report { C.search_convpath("UTF-8", "ASCII", false) }
report { C.search_convpath("UTF-8", "ASCII", 0x18000) }
report { C.search_convpath("UTF-8", "ASCII", 0, xml: :text) }
class BadFlags
  def to_int = "0"
end
report { C.search_convpath("UTF-8", "ASCII", BadFlags.new) }
mark = C.search_convpath("ASCII", "UTF-8", newline: :cr).last
p mark.encoding.name, mark.frozen?
mark << "!"
p C.search_convpath("ASCII", "UTF-8", newline: :cr).last
