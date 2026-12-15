# Symbol#start_with?, Symbol#end_with?, String#start_with?, String#end_with?

class ToStrOk
  def initialize(s)
    @s = s
  end

  def to_str
    @s
  end
end

class ToStrBad
  def to_str
    123
  end
end

class ToStrBoom
  def to_str
    raise "BOOM_TO_STR"
  end
end

class NoToStr
end

class SubStr < String
end

# 0 arguments
p [:zero_sym, :foobar.start_with?, :foobar.end_with?, :"".start_with?, :"".end_with?]
p [:zero_str, "foobar".start_with?, "foobar".end_with?, "".start_with?, "".end_with?]

# 1 and multiple string arguments
p [:sym_s1, :foobar.start_with?("foo"), :foobar.start_with?("bar")]
p [:sym_s2, :foobar.start_with?("x", "fo"), :foobar.start_with?("x", "y")]
p [:sym_s5, :foobar.start_with?("a", "b", "c", "d", "fo")]
p [:sym_e1, :foobar.end_with?("bar"), :foobar.end_with?("foo")]
p [:sym_e2, :foobar.end_with?("x", "ar"), :foobar.end_with?("x", "y")]
p [:sym_e5, :foobar.end_with?("a", "b", "c", "d", "ar")]

# Empty strings, empty symbols, multibyte UTF-8
p [:empty, :foobar.start_with?(""), :foobar.end_with?(""), :"".start_with?(""), :"".end_with?("")]
p [:utf8, :"café".start_with?("caf"), :"café".end_with?("fé"), :"日本語".start_with?("日"), :"日本語".end_with?("語")]

# Regexp in start_with? and $~ / Regexp.last_match updates
/xyz/ =~ "xyz"
before_m = $~&.to_s
r_re = :foobar.start_with?("x", /f(oo)/)
p [:re_match, before_m, r_re, $~&.to_a]

r_re_no = :foobar.start_with?(/bar/)
p [:re_nomatch, r_re_no, $~]

p [:re_mid, :foobar.start_with?(/oo/), :foobar.start_with?(/fo/)]

/xyz/ =~ "xyz"
p [:re_fail_then_str, :foobar.start_with?(/bar/, "fo"), $~]

/xyz/ =~ "xyz"
p [:str_hit_then_re, :foobar.start_with?("fo", /f(oo)/), $~&.to_s]

# Short-circuiting skips type checking and #to_str on later arguments
p [:sym_short_s, :foobar.start_with?("fo", 123), :foobar.start_with?("fo", ToStrBoom.new)]
p [:sym_short_e, :foobar.end_with?("ar", 123), :foobar.end_with?("ar", ToStrBoom.new)]
p [:str_short_s, "foobar".start_with?("fo", 123), "foobar".start_with?("fo", ToStrBoom.new)]
p [:str_short_e, "foobar".end_with?("ar", 123), "foobar".end_with?("ar", ToStrBoom.new)]

# #to_str coercion and String subclasses (including > 4 args)
p [:tostr_sym, :foobar.start_with?(ToStrOk.new("x"), ToStrOk.new("fo")), :foobar.end_with?(ToStrOk.new("x"), ToStrOk.new("ar"))]
p [:tostr_5, :foobar.start_with?("a", "b", "c", "d", ToStrOk.new("fo"))]
p [:substr, :foobar.start_with?(SubStr.new("fo")), :foobar.end_with?(SubStr.new("ar"))]

# Unused block ignored
p [:blk, :foobar.start_with?("fo") { raise "NO" }, :foobar.end_with?("ar") { raise "NO" },
   "foobar".start_with?("fo") { raise "NO" }, "foobar".end_with?("ar") { raise "NO" }]

# Receiver mutation inside #to_str on String
s = +"abc"
mut = Object.new
mut.define_singleton_method(:to_str) { s.replace("xyz"); "xy" }
p [:mut_in_tostr, s.start_with?(mut), s]

# Invalid argument types raise TypeError with CRuby's message
[
  [:end_re, -> { :foobar.end_with?(/bar/) }],
  [:s_int, -> { :foobar.start_with?("x", 123) }],
  [:s_sym, -> { :foobar.start_with?("x", :fo) }],
  [:s_nil, -> { :foobar.start_with?(nil) }],
  [:s_true, -> { :foobar.start_with?(true) }],
  [:s_false, -> { :foobar.start_with?(false) }],
  [:s_obj, -> { :foobar.start_with?(NoToStr.new) }],
  [:s_cls, -> { :foobar.start_with?(String) }],
  [:s_tostr_bad, -> { :foobar.start_with?(ToStrBad.new) }],
  [:e_int, -> { :foobar.end_with?("x", 123) }],
  [:e_sym, -> { :foobar.end_with?("x", :ar) }],
  [:e_tostr_bad, -> { :foobar.end_with?(ToStrBad.new) }],
  [:str_e_re, -> { "foobar".end_with?(/bar/) }]
].each do |label, fn|
  begin
    fn.call
    p [:unexpected, label]
  rescue => e
    p [:err, label, e.class, e.message]
  end
end
