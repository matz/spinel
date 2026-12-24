# URI() takes a URI, a String or an object with #to_str, and refuses
# anything else with an ArgumentError. Kernel.URI is the same function.
require "uri"
class Link
  def to_str = "http://link/"
end
def try
  p yield
rescue ArgumentError, URI::InvalidURIError => e
  puts "#{e.class}: #{e.message}"
end
u = URI("http://h/a")
p u, URI(u).equal?(u)
p Kernel.URI("http://k/").host
p URI(Link.new).host
try { URI(nil) }
try { URI(5) }
try { URI(:"http://h/") }
try { URI("a b") }
p %w[http://a/ http://b/].map { |s| URI(s).host }
p %w[http://a/ http://b/].map(&method(:URI)).map(&:host)
class Client
  def initialize(s) = @uri = URI(s)
  def host = @uri.host
end
p Client.new("http://c/").host
