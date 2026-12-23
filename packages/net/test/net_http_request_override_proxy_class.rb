# A program's own Net::HTTP#request, with a block, reached from #delete's
# self call on a Net::HTTP and on an instance of a class Net::HTTP.Proxy
# made: no connection is opened.
require "json"
require "net/http"

class Net::HTTP
  def request(req, &blk)
    blk.call(req) unless blk.nil?
    req
  end
end

def ask(x, req) = x.request(req) { |r| puts r.class }

ask(["x", Net::HTTP.new("example.com", 80)][1], Net::HTTP::Get.new("/"))
p Net::HTTP.new("example.com", 80).delete("/a").class
proxy = Net::HTTP::Proxy("proxy.example", 8080)
p proxy.new("example.com", 80).delete("/b").path
p proxy.new("example.com", 80).proxy?
