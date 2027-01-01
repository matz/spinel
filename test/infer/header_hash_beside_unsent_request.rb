# A program that uses net/http's headers and sends no request: what types the
# headers of a response still types them.
require "net/http"

class Headers
  include Net::HTTPHeader
  def initialize(h) = initialize_http_header(h)
end
h = Headers.new({ "x-one" => "1" })
h["Accept"] = "text/html"
p h["accept"]
