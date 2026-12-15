# String#unicode_normalize, #unicode_normalize!, and #unicode_normalized?

# respond_to? and Method / UnboundMethod captured before first normalization call
p ["é".respond_to?(:unicode_normalize), "é".respond_to?(:unicode_normalize!), "é".respond_to?(:unicode_normalized?)]
m_before = "é".method(:unicode_normalize)
um_before = String.instance_method(:unicode_normalize)

# Lazy loading on first call must not clobber a sibling override or resurrect
# undef_method on String.
class String
  alias __orig_unorm_bang unicode_normalize!
  alias __orig_unorm_pred unicode_normalized?
  def unicode_normalize!(form = :nfc)
    [:my_override, form]
  end
  undef_method :unicode_normalized?
end
p m_before.call(:nfd).codepoints
p (+"é").unicode_normalize!(:nfd)
p "é".respond_to?(:unicode_normalized?)
class String
  alias unicode_normalize! __orig_unorm_bang
  alias unicode_normalized? __orig_unorm_pred
  undef_method :__orig_unorm_bang
  undef_method :__orig_unorm_pred
end

p m_before.call(:nfc).codepoints
p um_before.bind("é").call(:nfd).codepoints

# Default (:nfc), :nfc, :nfd, :nfkc, :nfkd
p "é".unicode_normalize(:nfd).codepoints
p "e\u0301".unicode_normalize.codepoints
p "e\u0301".unicode_normalize(:nfc).codepoints
p "ﬁ".unicode_normalize(:nfkc)
p "ﬁ".unicode_normalize(:nfkd)
p "ﬁ".unicode_normalize(:nfc) == "ﬁ"
p "é".unicode_normalize(:nfd) { :unused }.codepoints

# Hangul composition/decomposition and canonical ordering
hangul_nfd = "한글".unicode_normalize(:nfd)
p [hangul_nfd.codepoints, hangul_nfd.unicode_normalize(:nfc) == "한글"]
p "a\u0301\u0327".unicode_normalize(:nfd).codepoints

# unicode_normalized?
p "é".unicode_normalized?
p "é".unicode_normalized?(:nfc)
p "é".unicode_normalized?(:nfd)
p "e\u0301".unicode_normalized?(:nfd)
p "e\u0301".unicode_normalized?(:nfc)
p "ﬁ".unicode_normalized?(:nfc)
p "ﬁ".unicode_normalized?(:nfkc)
p "ﬁ".unicode_normalized?(:nfkd)

# unicode_normalize! mutates in place and returns self even when unchanged
s = +"e\u0301"
r = s.unicode_normalize!
p [r.equal?(s), s == "é"]
s2 = +"abc"
p s2.unicode_normalize!.equal?(s2)
s3 = +"ﬁ"
p [s3.unicode_normalize!(:nfkc).equal?(s3), s3]

# US-ASCII
ascii = "hello".encode(Encoding::US_ASCII)
p [ascii.unicode_normalize(:nfd), ascii.unicode_normalized?(:nfd)]

# String subclass
class SubStr < String; end
p [SubStr.new("é").unicode_normalize(:nfd).codepoints, SubStr.new("é").unicode_normalize(:nfd).class]
sub = SubStr.new("e\u0301")
sub_r = sub.unicode_normalize!
p [sub_r.equal?(sub), sub_r.class, sub == "é"]

# Error paths: FrozenError, invalid form ArgumentError, arity ArgumentError, ASCII-8BIT CompatibilityError
begin
  "é".unicode_normalize!
  p :no_err
rescue => e
  p [:frozen, e.class]
end

begin
  "é".unicode_normalize!(:bogus)
  p :no_err
rescue => e
  p [:frozen_bogus, e.class, e.message]
end

begin
  "é".unicode_normalize(:bogus)
  p :no_err
rescue => e
  p [:bogus, e.class, e.message]
end

begin
  "é".unicode_normalized?(:bogus)
  p :no_err
rescue => e
  p [:bogus_q, e.class, e.message]
end

begin
  "é".unicode_normalize(bad: 1)
  p :no_err
rescue => e
  p [:kw1, e.class, e.message]
end

begin
  "é".unicode_normalize(:nfc, bad: 1)
  p :no_err
rescue => e
  p [:kw2, e.class, e.message]
end

begin
  "é".unicode_normalize(:nfc, :nfd)
  p :no_err
rescue => e
  p [:arity, e.class]
end

begin
  "é".b.unicode_normalize
  p :no_err
rescue => e
  p [:bin, e.class, e.message]
end

begin
  "é".b.unicode_normalized?
  p :no_err
rescue => e
  p [:bin_q, e.class, e.message]
end
