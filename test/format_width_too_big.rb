# spinel: int64
# A width, a precision or an argument number that does not fit in a C int
def t(name)
  puts "#{name}: #{yield.inspect}"
rescue StandardError, NotImplementedError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
t("wide") { "%99999999999d" % [1] }
t("prec") { "%.99999999999d" % [1] }
t("nth big") { "%99999999999$d" % [1] }
class TI; def initialize(n) = @n = n; def to_int = @n; end
B = 3 * 10**9
t("star prec digits") { "%.*2147483648d" % [1, 2] }
t("lit prec digits") { "%.2147483648d" % [1] }
t("star width digits") { "%*2147483648d" % [1, 2] }
t("float width") { "%*d" % [3e9, 1] }
t("float prec") { "%.*d" % [3e9, 1] }
t("neg float width") { "%*d" % [-3e9, 1] }
t("to_int width") { "%*d" % [TI.new(B), 1] }
t("to_int prec") { "%.*d" % [TI.new(B), 1] }
t("int width") { "%*d" % [B, 1] }
t("neg int width") { "%*d" % [-B, 1] }
t("ok float") { "%*d" % [5.9, 1] }
t("ok to_int") { "%*d" % [TI.new(4), 1] }
t("huge float") { "%*d" % [1e30, 1] }
t("nan") { "%*d" % [Float::NAN, 1] }
