require "openssl"

# Digest's one-shot forms raise for a nil data argument as CRuby does, rather
# than answering the digest of nothing. Only a call with no argument reads the
# object's own state; #base64digest alone also takes nil that way.
D = OpenSSL::Digest

def show(label)
  puts "#{label}: #{yield}"
rescue TypeError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

def hex(data) = D.hexdigest("SHA256", data)
def raw(data) = D.digest("SHA256", data).unpack1("H*")
def b64(data) = D.base64digest("SHA256", data)
def obj_hex(data) = D.new("SHA256").hexdigest(data)
def obj_raw(data) = D.new("SHA256").digest(data).unpack1("H*")
def obj_b64(data) = D.new("SHA256").base64digest(data)
def sub_hex(data) = D::SHA256.new.hexdigest(data)

["x", nil].each_with_index do |_, i|
  show("hex #{i}") { i == 0 ? hex("x") : hex(nil) }
  show("digest #{i}") { i == 0 ? raw("x") : raw(nil) }
  show("base64 #{i}") { i == 0 ? b64("x") : b64(nil) }
  show("object hex #{i}") { i == 0 ? obj_hex("x") : obj_hex(nil) }
  show("object digest #{i}") { i == 0 ? obj_raw("x") : obj_raw(nil) }
  show("object base64 #{i}") { i == 0 ? obj_b64("x") : obj_b64(nil) }
  show("subclass object hex #{i}") { i == 0 ? sub_hex("x") : sub_hex(nil) }
end

show("literal nil") { D.hexdigest("SHA256", nil) }
show("unknown name, nil data") { D.digest("bogus", nil) }

# The argument-less forms read what was fed; a nil argument resets first.
d = D.new("SHA256")
d.update("x")
show("no argument") { d.hexdigest }
show("no argument digest") { d.digest.unpack1("H*") }
show("nil argument") { d.hexdigest(nil) }
show("after the refusal") { d.hexdigest }

# #hexdigest does not go through a subclass's #digest, so one that hands its
# nil default on to super leaves #hexdigest working, as in CRuby.
class Forwarding < OpenSSL::Digest::SHA256
  def digest(data = nil) = super
end
show("override, hexdigest") { Forwarding.new("x").hexdigest }
show("override, hexdigest data") { Forwarding.new.hexdigest("x") }
show("override, digest") { Forwarding.new("x").digest.unpack1("H*") }

# A Symbol is an argument like any other, whatever its name.
def fed = D.new("SHA256").update("a")
show("symbol digest") { fed.digest(:__sp_absent).unpack1("H*") }
show("symbol hexdigest") { fed.hexdigest(:__sp_absent) }
def arity
  yield
rescue ArgumentError => e
  e.message
end
puts arity { fed.digest("a", "b") }
puts arity { fed.hexdigest("a", "b") }
