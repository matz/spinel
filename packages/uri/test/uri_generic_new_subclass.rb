# URI::Generic#initialize takes CRuby's 9..11 arguments
# (scheme, userinfo, host, port, registry, path, opaque, query, fragment, parser, arg_check)
# and dispatches to check_* / set_* hooks so subclasses such as URI::GID work.
require "uri"

# Direct URI::Generic.new with 9, 10, and 11 arguments
u9 = URI::Generic.new("http", "user:pw", "example.com", "8080", nil, "/a/b", nil, "k=1 2", "top")
puts [u9.scheme, u9.userinfo, u9.host, u9.port, u9.path, u9.query, u9.fragment].inspect

u10 = URI::Generic.new("urn", nil, nil, nil, nil, nil, "isbn:1234", nil, nil, URI::RFC2396_PARSER)
puts [u10.scheme, u10.opaque, u10.parser == URI::RFC2396_PARSER].inspect

u11 = URI::Generic.new("https", "me", "example.org", "443", nil, "/p", nil, "q=1", "f", URI::DEFAULT_PARSER, true)
puts [u11.scheme, u11.userinfo, u11.host, u11.port, u11.path, u11.query, u11.fragment].inspect

# Checked construction brackets bare IPv6 hosts via hostname=
u_ipv6 = URI::Generic.new("http", nil, "::1", nil, nil, "/", nil, nil, nil, URI::DEFAULT_PARSER, true)
puts [u_ipv6.host, u_ipv6.hostname].inspect

# Query before opaque during construction (build/for/new)
u_oq1 = URI::Generic.build(scheme: "urn", opaque: "isbn:1", query: "x")
u_oq2 = URI.for("urn", nil, nil, nil, nil, nil, "isbn:1", "x", nil)
u_oq3 = URI::Generic.new("urn", nil, nil, nil, nil, nil, "isbn:1", "x", nil, URI::DEFAULT_PARSER, true)
puts [[u_oq1.opaque, u_oq1.query], [u_oq2.opaque, u_oq2.query], [u_oq3.opaque, u_oq3.query]].inspect

# URI.split + parser + arg_check pattern used by URI::GID.parse
class CustomURI < URI::Generic
  attr_reader :checked, :set_log

  def self.parse_checked(str)
    parts = URI.split(str)
    new(parts[0], parts[1], parts[2], parts[3], parts[4], parts[5], parts[6], parts[7], parts[8], URI::DEFAULT_PARSER, true)
  end

  def check_scheme(v)
    @checked ||= []
    @checked << [:scheme, v]
    raise URI::BadURIError, "bad scheme" unless v == "custom"
    true
  end

  def check_path(v)
    @checked ||= []
    @checked << [:path, v]
    raise URI::InvalidComponentError, "empty path" if v.nil? || v.empty?
    true
  end

  def set_path(v)
    @set_log ||= []
    @set_log << [:path, v]
    super
  end

  def query=(v)
    @set_log ||= []
    @set_log << [:query=, v]
    super
  end

  private

  def check_host(v)
    @checked ||= []
    @checked << [:host, v]
    super
  end
end

c = CustomURI.parse_checked("custom://app/Model/42?a=1")
puts [c.scheme, c.host, c.path, c.query, c.checked, c.set_log].inspect

b = CustomURI.build(scheme: "custom", host: "app", path: "/Model/7", query: "k=v")
puts [b.scheme, b.host, b.path, b.query, b.checked, b.set_log].inspect

u_unchecked = CustomURI.new("custom", nil, "app", nil, nil, "/Model/9", nil, "b=2", nil)
puts [u_unchecked.scheme, u_unchecked.host, u_unchecked.path, u_unchecked.query, u_unchecked.set_log].inspect

begin
  CustomURI.parse_checked("http://app/Model/42")
rescue URI::BadURIError => e
  puts "bad_scheme: #{e.message}"
end

begin
  CustomURI.parse_checked("custom://app")
rescue URI::InvalidComponentError => e
  puts "bad_path: #{e.message}"
end

# Nil path normalizes to "" when opaque is nil, stays nil when opaque is set
u_nopath = URI::HTTP.new("http", nil, "example.com", nil, nil, nil, nil, nil, nil, URI::DEFAULT_PARSER, true)
puts [u_nopath.path, u_nopath.request_uri, u_nopath.hierarchical?].inspect
u_op = URI::Generic.new("mailto", nil, nil, nil, nil, nil, "a@b", nil, nil, URI::DEFAULT_PARSER, true)
puts [u_op.path, u_op.opaque, u_op.hierarchical?].inspect

# Checked mode invokes userinfo= for nil; unchecked mode invokes fragment=
class HookURI < URI::Generic
  attr_reader :hooks

  def userinfo=(v)
    @hooks ||= []
    @hooks << [:userinfo=, v]
    super
  end

  def fragment=(v)
    @hooks ||= []
    @hooks << [:fragment=, v]
    super
  end
end

h_chk = HookURI.new("http", nil, "example.com", nil, nil, "/", nil, nil, "sec", URI::DEFAULT_PARSER, true)
puts h_chk.hooks.inspect
h_unchk = HookURI.new("http", nil, "example.com", nil, nil, "/", nil, nil, "sec")
puts h_unchk.hooks.inspect
