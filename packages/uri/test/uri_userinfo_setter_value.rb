# URI::Generic#userinfo= gives [user, password] (or nil for nil), as CRuby's
# does, when called with send or through a Method.
# spinel: share
require "uri"

# Has the same writer, so a call on either class finds its method at run time.
class Settings
  def userinfo=(v); @userinfo = v; end
end

def set_userinfo(x, v) = [x.send(:userinfo=, v), x.method(:userinfo=).call(v)]

u = URI("http://example.com/")
p u.send(:userinfo=, "u:p"), u.userinfo
p u.method(:userinfo=).call("alice"), u.userinfo
pair = ["bob", "sec"]
r = u.send(:userinfo=, pair)
p r, r.equal?(pair), u.userinfo
p u.method(:userinfo=).call(["carol:pw"]), u.userinfo
p u.send(:userinfo=, ""), u.userinfo
u.userinfo = "keep:me"
p u.send(:userinfo=, nil), u.method(:userinfo=).call(nil), u.userinfo

p set_userinfo(Settings.new, "u:p")
p set_userinfo(u, "u:p"), u.userinfo
p set_userinfo(u, ["x", "y"]), u.userinfo
p set_userinfo(u, nil), u.userinfo

# false is no user, and an Array holds a user and at most a password.
u.userinfo = "keep:me"
p set_userinfo(u, false), u.userinfo
u.userinfo = "keep:me"
p set_userinfo(u, [false]), u.userinfo
u.userinfo = "keep:me"
[[], ["a", "b", "c"]].each do |v|
  u.send(:userinfo=, v)
rescue ArgumentError => e
  p [e.class, e.message], u.userinfo
end

# Direct assignment still gives the right-hand side.
p (u.userinfo = "u:p"), u.userinfo
