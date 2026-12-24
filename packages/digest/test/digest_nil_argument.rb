# A nil passed to digest or hexdigest is an argument, and not the absence of
# one: it is refused, and does not answer the running digest. base64digest
# takes it as absent, as CRuby's does.
require "digest"
class Rev < Digest::Class
  def initialize = @b = +""
  def update(s) = (@b << s; self)
  alias << update
  def reset = (@b = +""; self)
  private def finish = @b.reverse
end
def try
  p yield
rescue TypeError => e
  puts "#{e.class}: #{e.message}"
end
d = Digest::MD5.new
d << "abc"
try { d.hexdigest }
try { d.base64digest }
try { d.digest.bytesize }
try { d.hexdigest("a") }
try { d.hexdigest }
try { d.hexdigest(nil) }
try { d.base64digest(nil) }
try { d.digest(nil) }
config = { "body" => "x" }
try { Digest::SHA256.new.hexdigest(config["body"]) }
try { Digest::SHA256.new.hexdigest(config["missing"]) }
r = Rev.new
r << "ab"
try { r.hexdigest }
try { r.digest("cd") }
try { r.digest(nil) }
