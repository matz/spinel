# Lazy scheme registry, frozen parser constants, opts isolation, and byte tables,
# diffed against CRuby.
require "uri"

p [:const_SCHEMES, URI.const_defined?(:SCHEMES)]
p [:tbl_consts,
   URI::TBLENCURICOMP_.frozen?, URI::TBLENCURICOMP_.size,
   URI::TBLENCWWWCOMP_.frozen?, URI::TBLENCWWWCOMP_.size,
   URI::TBLDECWWWCOMP_.frozen?, URI::TBLDECWWWCOMP_.size]
p [:parsers_frozen,
   URI::RFC2396_PARSER.frozen?,
   URI::RFC3986_PARSER.frozen?,
   URI::DEFAULT_PARSER.frozen?,
   URI::RFC2396_PARSER.pattern.frozen?,
   URI::RFC2396_PARSER.regexp.frozen?,
   URI::RFC3986_PARSER.regexp.frozen?]
p [:parsers_memoized,
   URI::RFC2396_PARSER.pattern.equal?(URI::RFC2396_PARSER.pattern),
   URI::RFC2396_PARSER.regexp.equal?(URI::RFC2396_PARSER.regexp),
   URI::RFC3986_PARSER.regexp.equal?(URI::RFC3986_PARSER.regexp)]

%i[SCHEME USERINFO HOST ABS_PATH REL_PATH QUERY FRAGMENT OPAQUE PORT].each do |k|
  p [:uri_re, k, URI.const_get(k).equal?(URI::RFC3986_PARSER.regexp[k])]
end

enc_uri_ok = (0..255).all? { |i| URI::TBLENCURICOMP_[i.chr] == format("%%%02X", i) }
enc_www_ok = (0..255).all? { |i| URI::TBLENCWWWCOMP_[i.chr] == (i == 32 ? "+" : format("%%%02X", i)) }
dec_www_ok = URI::TBLDECWWWCOMP_["+"] == " " && (0..255).all? do |i|
  h = i >> 4
  l = i & 15
  [format("%%%X%X", h, l), format("%%%x%X", h, l), format("%%%X%x", h, l), format("%%%x%x", h, l)].all? do |k|
    URI::TBLDECWWWCOMP_[k] == i.chr
  end
end
p [:tbl_exact, enc_uri_ok, enc_www_ok, dec_www_ok]

h = { HOSTNAME: "[a-z]+" }
custom = URI::RFC2396_Parser.new(h)
h[:HOSTNAME] = "[0-9]+"
p [:custom_opts_isolated, custom.pattern[:HOSTNAME], custom.regexp[:HOST].match?("abc"), custom.regexp[:HOST].match?("ABC")]

custom_frozen = URI::RFC2396_Parser.new(HOSTNAME: "[a-z]+").freeze
p [:custom_frozen, custom_frozen.frozen?, custom_frozen.pattern[:HOSTNAME], custom_frozen.regexp[:HOST].match?("abc")]

p3986_frozen = URI::RFC3986_Parser.new.freeze
p [:p3986_frozen, p3986_frozen.frozen?, p3986_frozen.regexp[:HOST].match?("[::1]")]

class CustomLazyURI < URI::Generic
  DEFAULT_PORT = 9999
  def self.default_port; 9999; end
end
p [:register_ret, URI.register_scheme("custom", CustomLazyURI) == CustomLazyURI]
sl = URI.scheme_list
p [:scheme_list_keys, sl.keys.sort]
sl["BOGUS"] = String
sl.delete("HTTP")
p [:scheme_list_isolated, URI.scheme_list.key?("BOGUS"), URI.scheme_list["HTTP"] == URI::HTTP]
p [:parse_custom, URI.parse("custom://host/path").class, URI.parse("custom://host/path").port]

p [:mailto_hdr, URI::MailTo::HEADER_REGEXP.match?("subject=hi&cc=bob"), URI::MailTo::HEADER_REGEXP.match?("bad")]
class LikeStr
  def to_str; "https://like.example/y"; end
end
p [:split_to_str, URI.split(LikeStr.new)]
p [:uri_respond_schemes, URI.respond_to?(:schemes), URI.respond_to?(:default_schemes)]
