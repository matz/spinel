# HTTPGenericRequest#exec, #set_body_internal and #body_exist?, and the
# response classes' body_permitted?, exception_type and #code_type, as
# CRuby's. The request is written to a StringIO through Net::BufferedIO.
require "net/http"
require "stringio"

def written(req, ver, path)
  io = StringIO.new(+"")
  req.exec(Net::BufferedIO.new(io), ver, path)
  io.string.split("\r\n", -1).map { |l| l.start_with?("User-Agent") ? "User-Agent: -" : l }
end

p written(Net::HTTPGenericRequest.new("GET", false, true, "/a"), "1.0", "/other")
post = Net::HTTPGenericRequest.new("POST", true, true, "/a", "Content-Type" => "text/plain")
post.body = "Some Content"
p written(post, "1.1", "/a")
p written(Net::HTTPGenericRequest.new("POST", true, true, "/empty"), "1.1", "/empty")

s = Net::HTTPGenericRequest.new("POST", true, true, "/s", "Content-Length" => "4")
s.body_stream = StringIO.new("a" * 6)
p written(s, "1.1", "/s")
c = Net::HTTPGenericRequest.new("POST", true, true, "/c", "Transfer-Encoding" => "chunked")
c.body_stream = StringIO.new("x" * 20000)
p written(c, "1.1", "/c").map { |l| l.size > 40 ? "#{l[0]}*#{l.size}" : l }
bad = Net::HTTPGenericRequest.new("POST", true, true, "/bad")
bad.body_stream = StringIO.new("no length")
begin
  written(bad, "1.1", "/bad")
rescue ArgumentError => e
  p e.message
end

r = Net::HTTPGenericRequest.new("POST", true, true, "/b")
r.set_body_internal("body")
p r.body
begin
  r.set_body_internal("again")
rescue ArgumentError => e
  p e.message
end
r.set_body_internal(nil)
p r.body
p [Net::HTTPGenericRequest.new("POST", true, false, "/").body_exist?,
   Net::HTTPGenericRequest.new("GET", false, true, "/").body_exist?]

[Net::HTTPUnknownResponse, Net::HTTPInformation, Net::HTTPContinue, Net::HTTPSuccess,
 Net::HTTPOK, Net::HTTPNoContent, Net::HTTPResetContent, Net::HTTPRedirection,
 Net::HTTPNotModified, Net::HTTPFound, Net::HTTPClientError, Net::HTTPNotFound,
 Net::HTTPServerError].each do |k|
  p [k, k.body_permitted?, k.exception_type, k::HAS_BODY, k::EXCEPTION_TYPE,
     k.new("1.1", "200", "x").code_type]
end
begin
  Net::HTTPNotFound.new("1.1", "404", "Not Found").value
rescue Net::HTTPClientException => e
  p [e.class, e.message]
end
