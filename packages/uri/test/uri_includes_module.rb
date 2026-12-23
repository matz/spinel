# URI::Generic includes the module URI, so a URI object is_a?(URI)
require "uri"
u = URI.parse("http://a.b/c?d=1")
p u.is_a?(URI), URI::Generic.include?(URI), URI::HTTPS.ancestors.include?(URI)
p u.host, u.path, u.to_s, URI.join("http://a/b", "c").to_s
p case URI("mailto:a@b.c") when URI then :uri else :other end
