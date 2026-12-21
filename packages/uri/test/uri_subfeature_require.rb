# CRuby's per-component uri/* requires find the bundled uri package.
require "uri/common"
require "uri/generic"
require "uri/http"
require "uri/https"
require "uri/file"
require "uri/ftp"
require "uri/mailto"
require "uri/ws"
require "uri/wss"
require "uri/ldap"
require "uri/ldaps"
require "uri/rfc2396_parser"
require "uri/rfc3986_parser"
require "uri/version"

u = URI.parse("https://example.com:8443/a/b?k=v")
puts [u.class, u.scheme, u.host, u.port, u.path, u.query].inspect
puts URI.encode_www_form_component("hello world/a+b")
puts URI::HTTP.superclass == URI::Generic
puts URI::VERSION.is_a?(String)
