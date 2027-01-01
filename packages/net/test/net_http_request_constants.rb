# Each request class's METHOD, REQUEST_HAS_BODY and RESPONSE_HAS_BODY, as
# CRuby's requests.rb has them, and the request an instance makes from them.
# No network.
require "net/http"

[Net::HTTP::Get, Net::HTTP::Head, Net::HTTP::Post, Net::HTTP::Put,
 Net::HTTP::Patch, Net::HTTP::Delete, Net::HTTP::Options, Net::HTTP::Trace,
 Net::HTTP::Propfind, Net::HTTP::Proppatch, Net::HTTP::Mkcol, Net::HTTP::Copy,
 Net::HTTP::Move, Net::HTTP::Lock, Net::HTTP::Unlock].each do |k|
  r = k.new("/")
  p [k::METHOD, k::REQUEST_HAS_BODY, k::RESPONSE_HAS_BODY,
     r.method, r.request_body_permitted?, r.response_body_permitted?]
end
p Net::HTTP::Get::METHOD.frozen?
p [Net::HTTP::HTTPVersion, Net::HTTP::HTTPVersion.frozen?]
