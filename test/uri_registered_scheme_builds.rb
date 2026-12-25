# URI.for builds a registered scheme's own class.
require "uri"
class URI::Chat < URI::Generic
end
URI.register_scheme("CHAT", URI::Chat)
["http://a.b:81/c?d=e#f", "mailto:a@b.c", "chat://h/r", "foo:bar", "/rel?q", "ftp://f/x;type=a"].each do |text|
  uri = URI.parse(text)
  puts [uri.class, uri.scheme.inspect, uri.host.inspect, uri.path.inspect, uri.query.inspect, uri.to_s].join(" ")
end
puts URI.join("http://a/b/c", "../d").to_s
